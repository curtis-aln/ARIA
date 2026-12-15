#include "o_vec_report.h"
#include <algorithm>
#include <iomanip>
#include <ostream>
#include <string>
#include "o_vec_format.h"

namespace ovec_debug
{
	void print_compact(std::ostream& out, const CompactData& d)
	{
		out << "[OVecDebug]"
			<< "  active=" << std::setw(6) << d.active
			<< "  free=" << std::setw(6) << d.free_slots
			<< "  arr=" << std::setw(6) << d.array_size
			<< "  fill=" << ascii_bar(d.fill_ratio, 20)
			<< "  ops=" << d.total_ops
			<< "\n";
	}

	void print_report(std::ostream& out, const ReportData& d)
	{
		const std::string sep = std::string(58, '-') + "\n";
		out << "\n" << sep;
		out << "  OVecDebug " << kEmDash << " Full Diagnostic Report\n";
		out << sep;
		section_capacity(out, d);
		section_memory(out, d);
		section_peaks(out, d);
		section_fragmentation(out, d);
		section_churn(out, d);
		section_operations(out, d);
		section_history(out, d);
		section_captures(out, d);
		out << sep;
	}

	void print_churn_histogram(std::ostream& out, bool has_slots, const ChurnEntries& entries)
	{
		if (!has_slots)
		{
			out << "  [Churn Histogram]  No data yet.\n";
			return;
		}
		const int shown = static_cast<int>(entries.size());
		const uint32_t max_c = shown > 0 ? entries[0].second : 1u;

		out << "  [Churn Histogram]  Top " << shown << " most reused slots:\n";
		for (const auto& [slot, count] : entries)
		{
			out << "    Slot #" << std::setw(6) << slot << "  "
				<< ascii_bar(static_cast<float>(count) / max_c, 24)
				<< "  " << kTimes << count << "\n";
		}
	}

	void print_diff(std::ostream& out, const SnapshotDiff& d)
	{
		out << "  [Snapshot Diff]  \"" << d.from_label
			<< "\"  " << kArrow << "  \"" << d.to_label
			<< "\"  (" << fmt_float(static_cast<float>(d.elapsed_ms), 2) << " ms)\n";
		out << "    Active:         " << fmt_signed(d.delta_active) << "\n";
		out << "    Free:           " << fmt_signed(d.delta_free) << "\n";
		out << "    Array size:     " << fmt_signed(d.delta_array_size) << "\n";
		out << "    Fill ratio:     " << fmt_signed(d.delta_fill_ratio) << "\n";
		out << "    Fragmentation:  " << fmt_signed(d.delta_fragmentation) << "\n";
		out << "    Emplaces:       +" << d.delta_emplaces << "\n";
		out << "    Adds:           +" << d.delta_adds << "\n";
		out << "    Removes:        +" << d.delta_removes << "\n";
		out << "    Failed adds:    +" << d.delta_failed_adds << "\n";
		out << "    Churn events:   +" << d.delta_churn << "\n";
	}
}