#pragma once
#include <cstdint>
#include <iosfwd>
#include <utility>
#include <vector>
#include "../model/o_vec_records.h"
#include "../model/o_vec_reports.h"
#include "../model/o_vec_stats.h"

// Printing takes plain data, never the debugger.
namespace ovec_debug
{
	struct CompactData
	{
		int active = 0, free_slots = 0, array_size = 0;
		float fill_ratio = 0.f;
		uint64_t total_ops = 0;
	};

	struct ReportData
	{
		// capacity
		int active = 0, free_slots = 0, array_size = 0, resize_buffering = 0;
		float fill_ratio = 0.f;
		size_t obj_size = 0;
		MemoryReport memory;
		// peaks (ms are measured from creation)
		int peak_active = 0, peak_array_size = 0, peak_free = 0;
		double peak_active_ms = 0, peak_array_ms = 0, peak_free_ms = 0;
		FragmentationReport frag{};
		// churn
		bool churn_has_slots = false;
		uint64_t churn_total = 0;
		float churn_avg = 0.f;
		uint32_t hot_slot = 0, hot_count = 0;
		// operations
		OpCounters counters;
		double uptime_ms = 0, ops_per_sec = 0;
		// history (oldest first) and labelled captures
		std::vector<int> history_active;
		std::vector<Snapshot> captures;
	};

	using ChurnEntries = std::vector<std::pair<uint32_t, uint32_t>>;   // (slot, count), hottest first

	void print_compact(std::ostream& out, const CompactData& d);
	void print_report(std::ostream& out, const ReportData& d);
	void print_churn_histogram(std::ostream& out, bool has_slots, const ChurnEntries& entries);
	void print_diff(std::ostream& out, const SnapshotDiff& d);

	// One printer per report section (o_vec_report_sections.cpp)
	void section_capacity(std::ostream& out, const ReportData& d);
	void section_memory(std::ostream& out, const ReportData& d);
	void section_peaks(std::ostream& out, const ReportData& d);
	void section_fragmentation(std::ostream& out, const ReportData& d);
	void section_churn(std::ostream& out, const ReportData& d);
	void section_operations(std::ostream& out, const ReportData& d);
	void section_history(std::ostream& out, const ReportData& d);
	void section_captures(std::ostream& out, const ReportData& d);
}