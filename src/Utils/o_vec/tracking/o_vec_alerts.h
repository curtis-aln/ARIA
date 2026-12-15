#pragma once
#include <functional>
#include <string>
#include "../model/o_vec_records.h"

namespace ovec_debug
{
	// Edge-triggered: an alert fires when a value crosses its threshold and re-arms once it drops back.
	class AlertMonitor
	{
	public:
		AlertConfig config;
		std::function<void(const std::string&)> callback;   // in addition to stderr

		void check_fill(float fill);
		void check_fragmentation(float frag);
		void check_churn(uint32_t slot, uint32_t reuse_count);   // fires when a slot reaches the limit
		void reset() { fill_hot_ = frag_hot_ = false; }

	private:
		void fire(const std::string& msg) const;
		bool fill_hot_ = false, frag_hot_ = false;
	};
}