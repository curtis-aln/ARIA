#include "o_vec_alerts.h"
#include <iomanip>
#include <iostream>
#include <sstream>

namespace ovec_debug
{
	namespace
	{
		std::string f3(float v)
		{
			std::ostringstream o;
			o << std::fixed << std::setprecision(3) << v;
			return o.str();
		}
	}

	void AlertMonitor::fire(const std::string& msg) const
	{
		const std::string tagged = "[OVecDebug ALERT] " + msg;
		if (config.print_to_stderr) std::cerr << tagged << "\n";
		if (callback) callback(tagged);
	}

	void AlertMonitor::check_fill(float fill)
	{
		const bool over = fill > config.max_fill_ratio;
		if (over && !fill_hot_)
			fire("Fill ratio " + f3(fill) + " exceeded threshold " + f3(config.max_fill_ratio));
		fill_hot_ = over;
	}

	void AlertMonitor::check_fragmentation(float frag)
	{
		const bool over = frag > config.max_fragmentation;
		if (over && !frag_hot_)
			fire("Fragmentation " + f3(frag) + " exceeded threshold " + f3(config.max_fragmentation));
		frag_hot_ = over;
	}

	void AlertMonitor::check_churn(uint32_t slot, uint32_t reuse_count)
	{
		if (reuse_count == config.max_slot_churn)
			fire("Slot #" + std::to_string(slot) + " hit churn threshold of " + std::to_string(config.max_slot_churn));
	}
}