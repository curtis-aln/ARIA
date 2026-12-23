#pragma once
#include "../i_tab.h"
#include <simulation/context/sim_snapshot.h>

class EnvironmentTab : public ITab
{
public:
	const char* label() const override { return "Environment"; }
	void draw(const SimSnapshot& snap, UiContext& ctx) override;
};