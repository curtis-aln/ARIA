#include "o_vec_report.h"
#include <algorithm>
#include <iomanip>
#include <ostream>
#include "o_vec_format.h"

namespace ovec_debug
{
	void section_capacity(std::ostream& out, const ReportData& d)
	{
		out << "  [Capacity]\n";
		out << "    Array size (active + free):  " << d.array_size << "\n";
		out << "    Active objects:              " << d.active << "\n";
		out << "    Free slots:                  " << d.free_slots << "\n";
		out << "    Fill ratio:                  " << ascii_bar(d.fill_ratio) << "\n";
		out << "    resize_buffering:            " << d.resize_buffering << "\n\n";
	}

	void section_memory(std::ostream& out, const ReportData& d)
	{
		const size_t heap = d.memory.used;
		out << "  [Memory (estimate)]\n";
		out << "    Total heap:  " << heap << " B  ("
			<< fmt_float(heap / 1024.0f, 1) << " KB)\n";
		out << "    Wasted:      " << d.memory.wasted << " B"
			<< "  (" << d.free_slots << " inactive slots " << kTimes << " "
			<< d.obj_size << " B)\n\n";
	}

	void section_peaks(std::ostream& out, const ReportData& d)
	{
		const auto ms = [](double v) { return fmt_float(static_cast<float>(v), 1); };
		out << "  [Peaks]\n";
		out << "    Peak active:      " << d.peak_active << "  (+" << ms(d.peak_active_ms) << " ms)\n";
		out << "    Peak array size:  " << d.peak_array_size << "  (+" << ms(d.peak_array_ms) << " ms)\n";
		out << "    Peak free count:  " << d.peak_free << "  (+" << ms(d.peak_free_ms) << " ms)\n\n";
	}

	void section_fragmentation(std::ostream& out, const ReportData& d)
	{
		const FragmentationReport& f = d.frag;
		out << "  [Fragmentation]\n";
		out << "    Score:               " << ascii_bar(f.fragmentation_score) << "\n";
		out << "    Hole count:          " << f.hole_count << "\n";
		out << "    Longest hole:        " << f.longest_hole << " slots\n";
		out << "    Longest active run:  " << f.longest_active_run << " slots\n";
		out << "    Min active index:    " << f.min_active_index << "\n";
		out << "    Max active index:    " << f.max_active_index << "\n";
		out << "    Spread ratio:        " << fmt_float(f.spread_ratio) << "\n\n";
	}

	void section_churn(std::ostream& out, const ReportData& d)
	{
		out << "  [Slot Churn]\n";
		out << "    Total reuse events:  " << d.churn_total << "\n";
		out << "    Avg per slot:        " << fmt_float(d.churn_avg) << "\n";
		if (d.churn_has_slots)
			out << "    Most churned:        slot #" << d.hot_slot
			<< "  (" << d.hot_count << " reuses)\n";
		out << "\n";
	}

	void section_operations(std::ostream& out, const ReportData& d)
	{
		const OpCounters& c = d.counters;
		out << "  [Operations]\n";
		out << "    Emplaces:          " << c.emplaces << "\n";
		out << "    Adds:              " << c.adds << "\n";
		out << "    Removes:           " << c.removes << "\n";
		out << "    Failed adds:       " << c.failed_adds << "\n";
		out << "    Resize grows:      " << c.resize_grows << "\n";
		out << "    Resize shrinks:    " << c.resize_shrinks << "\n";
		out << "    Integrity fails:   " << c.integrity_failures << "\n";
		out << "    Uptime:            " << fmt_float(static_cast<float>(d.uptime_ms), 1) << " ms\n";
		out << "    Ops/sec:           " << fmt_float(static_cast<float>(d.ops_per_sec), 0) << "\n\n";
	}

	void section_history(std::ostream& out, const ReportData& d)
	{
		if (d.history_active.empty()) return;
		const int max_a = *std::max_element(d.history_active.begin(), d.history_active.end());
		out << "  [History]  " << d.history_active.size() << " samples  peak=" << max_a << "\n";
		out << "    Active |" << sparkline(d.history_active, max_a) << "|\n\n";
	}

	void section_captures(std::ostream& out, const ReportData& d)
	{
		if (d.captures.empty()) return;
		out << "  [Snapshots]  " << d.captures.size() << " taken\n";
		out << "    " << std::left << std::setw(4) << "#" << std::setw(22) << "Label"
			<< std::setw(8) << "Active" << std::setw(10) << "Fill" << std::setw(10) << "Frag" << "\n";
		for (size_t i = 0; i < d.captures.size(); ++i)
		{
			const Snapshot& s = d.captures[i];
			out << "    " << std::left << std::setw(4) << i
				<< std::setw(22) << s.label.substr(0, 21)
				<< std::setw(8) << s.active_count
				<< std::setw(10) << fmt_float(s.fill_ratio)
				<< std::setw(10) << fmt_float(s.fragmentation) << "\n";
		}
		out << "\n";
	}
}