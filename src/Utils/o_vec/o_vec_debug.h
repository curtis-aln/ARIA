#pragma once

#include "o_vector.hpp"
#include "model/o_vec_clock.h"
#include "model/o_vec_records.h"
#include "model/o_vec_reports.h"
#include "model/o_vec_stats.h"
#include "o_vec_stats_builder.h"
#include "output/o_vec_format.h"
#include "output/o_vec_report.h"
#include "tracking/o_vec_alerts.h"
#include "tracking/o_vec_captures.h"
#include "tracking/o_vec_churn.h"
#include "tracking/o_vec_history.h"
#include "tracking/o_vec_peaks.h"
#include "adapter/o_vec_traits.h"
#include "adapter/o_vec_view.h"
#include "analysis/o_vec_fragmentation.h"
#include "analysis/o_vec_integrity.h"
#include "analysis/o_vec_memory.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <ios>
#include <iostream>
#include <ostream>
#include <ratio>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// ============================================================================
//  OVecDebug<Obj>  —  live diagnostic wrapper for o_vector<Obj>
//
//  Setup (one-time, in o_vector's private section):
//      template <class Obj2> friend class OVecDebug;
//
//  Note: o_vector::emplace() assigns object->id_ but o_vec_object defines
//  o_vec_index. This class uses o_vec_index (the struct definition). If your
//  Obj uses id_, find-replace o_vec_index -> id_ in this file.
//
//  Not thread-safe. Direct calls to the underlying vec_ that bypass
//  OVecDebug will not be tracked.
//
//  Quick-start:
//      o_vector<Cell>  cells(512);
//      OVecDebug<Cell> dbg(cells);
//
//      // Use dbg.* instead of cells.* for tracked operations
//      Cell* c = dbg.emplace();
//      dbg.remove(c);
//      dbg.record_sample();                // or set dbg.auto_history = true
//
//      int snap0 = dbg.take_snapshot("before_wave");
//      // ... do work ...
//      int snap1 = dbg.take_snapshot("after_wave");
//
//      dbg.integrity_check();
//      dbg.print_report();
//      dbg.print_diff(snap0, snap1);
//      dbg.print_churn_histogram();
// ============================================================================

template <class Obj>
class OVecDebug
{
	using Clock = ovec_debug::Clock;
	using TimePoint = ovec_debug::TimePoint;

public:
	// Plain structs now live in model/ (phase 1); aliases keep old names working.
	using Snapshot = ovec_debug::Snapshot;
	using SnapshotDiff = ovec_debug::SnapshotDiff;
	using FragmentationReport = ovec_debug::FragmentationReport;
	using AlertConfig = ovec_debug::AlertConfig;
	using Sample = ovec_debug::Sample;

	// ========================================================================
	//  COMPONENTS  (each owns one concern; every event is O(1))
	// ========================================================================

	ovec_debug::OpCounters   counters_;
	ovec_debug::PeakTracker  peaks_;
	ovec_debug::ChurnTracker churn_;
	ovec_debug::CaptureLog   captures_;
	ovec_debug::AlertMonitor alerts_;

	o_vector<Obj>* vec_ = nullptr;
	TimePoint           creation_time_;
	FragmentationReport frag_cache_{};      // last throttled scan, used for alerts
	uint64_t            frag_cache_at_op_ = 0;   // counters_.total_ops() when frag_cache_ was taken
	bool                frag_cache_valid_ = false;

	// ========================================================================
	//  PUBLIC CONFIGURATION
	// ========================================================================

	AlertConfig& alert_config = alerts_.config;
	// Optional: receives alert strings in addition to (or instead of) stderr
	std::function<void(const std::string&)>& alert_callback = alerts_.callback;

	// When true, every proxy operation automatically calls record_sample()
	bool auto_history = false;

	// Timestamped history (bounded ring, 4096 samples by default; see set_capacity)
	ovec_debug::RingBuffer<Sample> history;

	// Read-only aliases of the old public counters. Removed in phase 6; use counters_/peaks_.
	const uint64_t& total_emplaces = counters_.emplaces;
	const uint64_t& total_adds = counters_.adds;
	const uint64_t& total_removes = counters_.removes;
	const uint64_t& failed_adds = counters_.failed_adds;
	const uint64_t& resize_grow_events = counters_.resize_grows;
	const uint64_t& resize_shrink_events = counters_.resize_shrinks;
	const uint64_t& integrity_failures = counters_.integrity_failures;
	const int& peak_active = peaks_.active;
	const TimePoint& peak_active_time = peaks_.active_time;
	const int& peak_array_size = peaks_.array_size;
	const TimePoint& peak_array_size_time = peaks_.array_size_time;
	const int& peak_free_count = peaks_.free_count;
	const TimePoint& peak_free_count_time = peaks_.free_time;

	// ========================================================================
	//  INTERNAL HELPERS
	// ========================================================================

	// array_size is private in o_vector; every slot is either active or free,
	// so this reconstruction is exact.
	int infer_array_size() const
	{
		return vec_->active_objs + vec_->free_count; // friend access
	}

	float compute_fill_ratio() const
	{
		const int arr = infer_array_size();
		return (arr == 0) ? 0.0f : static_cast<float>(vec_->active_objs) / arr;
	}

	// Adapter + analysis (logic lives in analysis/*.cpp)
	ovec_debug::OVecView view() const { return ovec_debug::make_view(*vec_); }

	FragmentationReport compute_fragmentation() const
	{
		return ovec_debug::analyze_fragmentation(view());
	}

	void track_peaks()
	{
		peaks_.update(vec_->active_objs, infer_array_size(), vec_->free_count);
	}

	// Fill ratio is O(1) so it is checked on every op; the O(n) fragmentation
	// scan only runs every alerts_.config.frag_check_interval ops.
	void refresh_frag_cache()
	{
		frag_cache_ = compute_fragmentation();
		frag_cache_at_op_ = counters_.total_ops();
		frag_cache_valid_ = true;
		alerts_.check_fragmentation(frag_cache_.fragmentation_score);
	}

	// O(1) unless the throttle interval has elapsed. Called after every accepted op,
	// so removes (which create fragmentation) keep the cache fresh too.
	void maybe_refresh_frag_cache()
	{
		if (!frag_cache_valid_ || counters_.total_ops() - frag_cache_at_op_ >= alerts_.config.frag_check_interval)
			refresh_frag_cache();
	}

	void check_alerts()
	{
		alerts_.check_fill(compute_fill_ratio());
		maybe_refresh_frag_cache();
	}

	void record_sample_internal()
	{
		history.push({ Clock::now(), vec_->active_objs, vec_->free_count, infer_array_size() });
	}

	// After emplace/add: peaks, alerts, optional history sample
	void after_op()
	{
		track_peaks();
		check_alerts();
		if (auto_history) record_sample_internal();
	}

	bool slot_active(unsigned slot) const { return slot < vec_->active_.size() && vec_->active_[slot]; }

	// ---- Formatting --------------------------------------------------------

	// Deprecated forward (removed in phase 6): use ovec_debug::ascii_bar
	static std::string ascii_bar(float ratio, int width = 28) { return ovec_debug::ascii_bar(ratio, width); }

	double ms_from_creation() const
	{
		return std::chrono::duration<double, std::milli>(
			Clock::now() - creation_time_).count();
	}

	// ========================================================================
	//  CONSTRUCTION
	// ========================================================================
public:

	// Default constructor — call init() before using any other method.
	OVecDebug() = default;

	// Initialising constructor — equivalent to default-construct then init().
	explicit OVecDebug(o_vector<Obj>& vec)
	{
		create_food(vec);
	}

	// Bind this debugger to a vector. Safe to call once after default
	// construction. Resets all counters and history so the debugger starts
	// clean relative to the vector's current state.
	void create_food(o_vector<Obj>& vec)
	{
		vec_ = &vec;
		creation_time_ = Clock::now();

		// Reset all trackers so they reflect activity from this binding onwards.
		counters_ = {};
		peaks_ = {};
		churn_.clear();
		captures_.clear();
		alerts_.reset();
		history.clear();
		frag_cache_ = {};
		frag_cache_at_op_ = 0;
		frag_cache_valid_ = false;

		churn_.reserve(64);
		history.reserve(256);
		captures_.reserve(32);
	}

	// Returns true if init() has been called and a vector is bound.
	[[nodiscard]] bool is_initialised() const { return vec_ != nullptr; }

	OVecDebug(const OVecDebug&) = delete;
	OVecDebug& operator=(const OVecDebug&) = delete;

	uint32_t churn_at(uint32_t slot) const
	{
		return churn_.count_at(slot);
	}

	int active_count() const { return vec_->active_objs; }   // friend access
	int free_count()   const { return vec_->free_count; }   // friend access

	// ========================================================================
	//  PROXY OPERATIONS
	//  Use these instead of calling vec_.* directly so every operation is seen.
	// ========================================================================

	// Wraps o_vector::emplace(). If the array did not grow, a free slot was recycled.
	Obj* emplace(bool is_active = true, bool try_just_add = true)
	{
		const int arr_before = infer_array_size();
		Obj* obj = vec_->emplace(is_active, try_just_add);
		++counters_.emplaces;

		if (obj)
		{
			const uint32_t slot = OVecTraits<Obj>::slot_of(*obj);
			churn_.ensure(slot);
			if (infer_array_size() == arr_before)
				alerts_.check_churn(slot, churn_.record_reuse(slot));
		}
		after_op();
		return obj;
	}

	// Wraps o_vector::add(). Recycling a free slot always counts as churn.
	Obj* add()
	{
		Obj* obj = vec_->add();
		if (!obj)
		{
			++counters_.failed_adds;
			return nullptr;
		}
		++counters_.adds;
		const uint32_t slot = OVecTraits<Obj>::slot_of(*obj);
		alerts_.check_churn(slot, churn_.record_reuse(slot));
		after_op();
		return obj;
	}

	// Removes of inactive or out-of-range slots count as rejected_removes, not removes.
	// In-range rejects are still forwarded so o_vector prints its error message.
	void remove(Obj* obj)
	{
		if (!obj) return;
		const unsigned slot = OVecTraits<Obj>::slot_of(*obj);
		if (!slot_active(slot))
		{
			++counters_.rejected_removes;
			if (slot < vec_->active_.size()) vec_->remove(obj);
			return;
		}
		++counters_.removes;
		vec_->remove(obj);
		maybe_refresh_frag_cache();
		if (auto_history) record_sample_internal();
	}

	void remove(unsigned idx)
	{
		if (!slot_active(idx))
		{
			++counters_.rejected_removes;
			if (idx < vec_->active_.size()) vec_->remove(idx);
			return;
		}
		++counters_.removes;
		vec_->remove(idx);
		maybe_refresh_frag_cache();
		if (auto_history) record_sample_internal();
	}

	// Wraps o_vector::smart_resize() and classifies whether it grew or shrank
	void smart_resize()
	{
		const int arr_before = infer_array_size();
		vec_->smart_resize();
		const int arr_after = infer_array_size();

		if (arr_after > arr_before) ++counters_.resize_grows;
		else if (arr_after < arr_before) ++counters_.resize_shrinks;

		track_peaks();
	}

	// ========================================================================
	//  HISTORY
	// ========================================================================

	void record_sample() { record_sample_internal(); }
	void clear_history() { history.clear(); }

	// ========================================================================
	//  SNAPSHOTS
	// ========================================================================

	// Returns the index of the new snapshot for use with diff/print_diff
	int take_snapshot(const std::string& label = "")
	{
		const FragmentationReport fr = compute_fragmentation();
		Snapshot s;
		s.label = label.empty() ? ("snap_" + std::to_string(captures_.size())) : label;
		s.timestamp = Clock::now();
		s.active_count = vec_->active_objs;
		s.free_count = vec_->free_count;  // friend
		s.array_size = infer_array_size();
		s.fill_ratio = compute_fill_ratio();
		s.fragmentation = fr.fragmentation_score;
		s.total_emplaces = total_emplaces;
		s.total_adds = total_adds;
		s.total_removes = total_removes;
		s.failed_adds = failed_adds;
		s.total_churn = churn_.total();
		return captures_.add(std::move(s));
	}

	// Element-wise signed delta from snapshot[a] to snapshot[b]
	SnapshotDiff diff_snapshots(int a, int b) const { return captures_.diff(a, b); }

	const Snapshot& get_snapshot(int i) const { return captures_[i]; }
	int             snapshot_count()    const { return static_cast<int>(captures_.size()); }

	// ========================================================================
	//  INTEGRITY CHECK  (checks live in analysis/o_vec_integrity.cpp)
	// ========================================================================

	// The id_-vs-slot check is the only one that needs Obj.
	void check_object_ids(ovec_debug::IntegrityReport& rep) const
	{
		for (const uint32_t slot : view().occupied_slots)
		{
			if (slot >= vec_->raw_object_store_.size()) continue;  // already reported as OccupiedRange
			const uint32_t stored = OVecTraits<Obj>::slot_of(vec_->raw_object_store_[slot]);
			if (stored != slot)
				rep.add(ovec_debug::IntegrityIssue::Kind::ObjectId, slot,
					"Object id_=" + std::to_string(stored) + " stored in slot " + std::to_string(slot));
		}
	}

	ovec_debug::IntegrityReport build_integrity_report() const
	{
		auto rep = ovec_debug::check_integrity(view());
		check_object_ids(rep);
		return rep;
	}

	// New API: returns the report, bumps the failure counter.
	ovec_debug::IntegrityReport check_integrity()
	{
		auto rep = build_integrity_report();
		if (!rep.ok()) ++counters_.integrity_failures;
		return rep;
	}

	// Old API: prints and returns ok. Now non-const (it bumps the failure counter).
	bool integrity_check(std::ostream& out = std::cerr)
	{
		const auto rep = build_integrity_report();
		for (const auto& i : rep.issues)
			out << "[INTEGRITY FAIL] " << i.detail << "\n";
		if (rep.ok())
			out << "[INTEGRITY OK] All checks passed. (array_size=" << rep.array_size << ")\n";
		else
			++counters_.integrity_failures;
		return rep.ok();
	}

	// ========================================================================
	//  ANALYSIS QUERIES
	// ========================================================================

	float               fill_ratio()           const { return compute_fill_ratio(); }
	FragmentationReport analyze_fragmentation() const { return compute_fragmentation(); }

	// Index of the slot that has been recycled the most times (lowest index on ties). O(1).
	uint32_t most_churned_slot() const { return churn_.hottest_slot(); }

	uint64_t total_churn() const { return churn_.total(); }
	// Average reuses per slot, over the whole array.
	float average_churn_per_slot() const
	{
		const int arr = infer_array_size();
		return arr == 0 ? 0.0f : static_cast<float>(churn_.total()) / static_cast<float>(arr);
	}

	double uptime_ms()    const { return ms_from_creation(); }

public:
	double ops_per_second() const
	{
		const double sec = uptime_ms() / 1000.0;
		return (sec < 1e-6) ? 0.0
			: static_cast<double>(counters_.total_ops()) / sec;
	}

	// Plain-data stats for UIs. Cached reuses the last throttled fragmentation scan
	// (falls back to a scan if none exists yet); Fresh always rescans. Does not mutate the debugger.
	ovec_debug::OVecStats stats(ovec_debug::StatsDepth depth = ovec_debug::StatsDepth::Cached) const
	{
		const bool use_cache = depth == ovec_debug::StatsDepth::Cached && frag_cache_valid_;
		const FragmentationReport frag = use_cache ? frag_cache_ : compute_fragmentation();
		const auto v = view();
		const auto mem = memory();
		const uint64_t age = use_cache ? counters_.total_ops() - frag_cache_at_op_ : 0;
		return ovec_debug::build_stats({ v, counters_, peaks_, churn_, frag, mem,
			captures_.size(), uptime_ms(), age });
	}

	ovec_debug::MemoryReport memory() const { return ovec_debug::estimate_memory(view()); }

	// Size-based bytes across all six o_vector containers (reserved bytes: memory().reserved)
	size_t estimated_heap_bytes() const { return memory().used; }

	// Bytes consumed by inactive slots sitting in raw_object_store_
	size_t wasted_bytes() const { return memory().wasted; }

	// ========================================================================
	//  REPORTING
	// ========================================================================

	// Single-line status — suitable for per-frame / per-tick logging
	void print_compact(std::ostream& out = std::cout) const
	{
		ovec_debug::CompactData d;
		d.active = vec_->active_objs;
		d.free_slots = vec_->free_count;
		d.array_size = infer_array_size();
		d.fill_ratio = compute_fill_ratio();
		d.total_ops = counters_.total_ops();
		ovec_debug::print_compact(out, d);
	}

	// Everything print_report needs, copied into plain data
	ovec_debug::ReportData make_report_data() const
	{
		ovec_debug::ReportData d;
		d.active = vec_->active_objs;
		d.free_slots = vec_->free_count;
		d.array_size = infer_array_size();
		d.resize_buffering = vec_->resize_buffering;
		d.fill_ratio = compute_fill_ratio();
		d.obj_size = sizeof(Obj);
		d.memory = memory();
		d.frag = compute_fragmentation();
		d.peak_active = peaks_.active;
		d.peak_array_size = peaks_.array_size;
		d.peak_free = peaks_.free_count;
		d.peak_active_ms = ovec_debug::ms_between(creation_time_, peaks_.active_time);
		d.peak_array_ms = ovec_debug::ms_between(creation_time_, peaks_.array_size_time);
		d.peak_free_ms = ovec_debug::ms_between(creation_time_, peaks_.free_time);
		d.churn_has_slots = churn_.tracked_slots() > 0;
		d.churn_total = churn_.total();
		d.churn_avg = average_churn_per_slot();
		d.hot_slot = churn_.hottest_slot();
		d.hot_count = churn_.count_at(d.hot_slot);
		d.counters = counters_;
		d.uptime_ms = uptime_ms();
		d.ops_per_sec = ops_per_second();
		for (const Sample& s : history) d.history_active.push_back(s.active);
		for (int i = 0; i < static_cast<int>(captures_.size()); ++i) d.captures.push_back(captures_[i]);
		return d;
	}

	// Full verbose report with all sections
	void print_report(std::ostream& out = std::cout) const
	{
		ovec_debug::print_report(out, make_report_data());
	}

	// Top-N most reused slots with a scaled ASCII bar chart
	void print_churn_histogram(std::ostream& out = std::cout, int top_n = 10) const
	{
		ovec_debug::print_churn_histogram(out, churn_.tracked_slots() > 0,
			churn_.top(static_cast<size_t>(std::max(top_n, 0))));
	}

	// Signed delta between two named snapshots
	void print_diff(int snap_a, int snap_b, std::ostream& out = std::cout) const
	{
		ovec_debug::print_diff(out, diff_snapshots(snap_a, snap_b));
	}

};