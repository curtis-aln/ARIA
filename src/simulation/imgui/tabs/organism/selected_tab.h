#pragma once
#include "organism_tab.h"

#include "food_view.h"       
#include "matter_view.h"  

class SelectedTab : public ITab
{
public:
	const char* label() const override { return "Selected"; }
	void draw(const SimSnapshot& snap, UiContext& ctx) override;

private:
	OrganismTab organism_;

	FoodView food_view_;           
	MatterView matter_view_; 

};