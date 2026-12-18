#pragma once
#include "ui_scale.h"
#include <algorithm>
#include <deque>
#include <functional>
#include <imgui.h>
#include <string>
#include <utility>

// Modal warning dialog with Continue / Cancel. Header-only, queues if several are raised at once.
//
//   WarningPopup warnings;   // one instance, alongside the main ImGui context
//
//   warnings.show("Reset world", "Every organism will be deleted.\nThis can't be undone.",
//                 [&] { ctx.push({ ... }); },                 // on continue
//                 {},                                         // on cancel (optional)
//                 WarningPopup::Severity::Danger);
//
//   warnings.draw();   // once per frame, main context, between ImGui::SFML::Update and Render
//
// Callbacks run inside draw() on the UI thread, so they can call ctx.push(...) directly.
// Esc = cancel. Enter = continue (not for Danger, where you have to click it).
// All sizes scale with ui::scale().
class WarningPopup
{
	enum class Result { None, Continue, Cancel };

public:
	enum class Severity { Info, Warning, Danger };

	struct Request
	{
		std::string title;
		std::string message;
		std::function<void()> on_continue;
		std::function<void()> on_cancel;          // optional
		std::string continue_label = "Continue";
		std::string cancel_label = "Cancel";
		Severity severity = Severity::Warning;
	};

	void show(Request req) { m_queue_.push_back(std::move(req)); }

	void show(std::string title, std::string message, std::function<void()> on_continue,
		std::function<void()> on_cancel = {}, const Severity severity = Severity::Warning)
	{
		Request r;
		r.title = std::move(title);
		r.message = std::move(message);
		r.on_continue = std::move(on_continue);
		r.on_cancel = std::move(on_cancel);
		r.severity = severity;
		show(std::move(r));
	}

	bool is_open() const { return !m_queue_.empty(); }

	void draw()
	{
		if (m_queue_.empty()) return;

		const Request& req = m_queue_.front();
		const float age = open_if_needed();
		const Result result = draw_modal(req, age, ease_out(age));

		if (result != Result::None)
			resolve(result);
	}

private:
	static constexpr const char* k_id = "##WarningPopup";
	static constexpr float k_width = 400.f;   // all of these are at 100% UI scale
	static constexpr float k_icon = 44.f;
	static constexpr float k_button_w = 112.f;
	static constexpr float k_button_h = 32.f;
	static constexpr float k_fade_time = 0.18f;
	static constexpr float k_key_grace = 0.15f;   // ignore keys at first so the key that opened it can't dismiss it

	static constexpr ImGuiWindowFlags k_flags =
		ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings;

	// ── Frame flow ───────────────────────────────────────────────────────

	// Opens the popup on the first frame of a request. Returns seconds since it opened.
	float open_if_needed()
	{
		if (!m_opened_)
		{
			ImGui::OpenPopup(k_id);
			m_opened_ = true;
			m_open_time_ = ImGui::GetTime();
		}
		return static_cast<float>(ImGui::GetTime() - m_open_time_);
	}

	// Fade + slight rise on open
	static float ease_out(const float age)
	{
		const float t = std::clamp(age / k_fade_time, 0.f, 1.f);
		return 1.f - (1.f - t) * (1.f - t);
	}

	Result draw_modal(const Request& req, const float age, const float e)
	{
		const float s = ui::scale();
		const ImVec4 acc = accent(req.severity);

		const ImVec2 centre = ImGui::GetMainViewport()->GetCenter();
		ImGui::SetNextWindowPos({ centre.x, centre.y + (1.f - e) * 10.f * s }, ImGuiCond_Always, { 0.5f, 0.5f });
		ImGui::SetNextWindowSize({ k_width * s, 0.f }, ImGuiCond_Always);   // y = 0 -> auto-fit height

		push_style(e, s);

		Result result = Result::None;
		if (ImGui::BeginPopupModal(k_id, nullptr, k_flags))
		{
			draw_accent_line(acc, s);
			draw_title(req, acc, s);
			draw_message(req);
			draw_separator();

			result = draw_buttons(req, acc, s);
			if (result == Result::None)
				result = read_keyboard(req, age);

			if (result != Result::None)
				ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
		}
		else
			result = Result::Cancel;   // popup got closed from elsewhere

		pop_style();
		return result;
	}

	void resolve(const Result result)
	{
		// Pop before invoking, so a callback can safely queue another warning.
		Request done = std::move(m_queue_.front());
		m_queue_.pop_front();
		m_opened_ = false;

		const auto& cb = result == Result::Continue ? done.on_continue : done.on_cancel;
		if (cb) cb();
	}

	// ── Style ────────────────────────────────────────────────────────────

	static void push_style(const float e, const float s)
	{
		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, e);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.f * s);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 22.f * s, 20.f * s });
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.f * s);
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, { 8.f * s, 10.f * s });
		ImGui::PushStyleColor(ImGuiCol_PopupBg, { 0.085f, 0.090f, 0.115f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_Border, { 1.f, 1.f, 1.f, 0.09f });
		ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, { 0.f, 0.f, 0.f, 0.60f });
	}

	static void pop_style()
	{
		ImGui::PopStyleColor(3);
		ImGui::PopStyleVar(6);
	}

	// ── Contents ─────────────────────────────────────────────────────────

	// Accent line along the top edge, fading out at both ends
	static void draw_accent_line(const ImVec4& acc, const float s)
	{
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const ImVec2 wp = ImGui::GetWindowPos();
		const float ww = ImGui::GetWindowWidth();

		const ImU32 clear = u32(acc, 0.f), solid = u32(acc, 1.f);
		const float x0 = wp.x + 12.f * s, x1 = wp.x + ww - 12.f * s, xm = (x0 + x1) * 0.5f;
		const float y0 = wp.y + 1.f * s, y1 = wp.y + 3.f * s;
		dl->AddRectFilledMultiColor({ x0, y0 }, { xm, y1 }, clear, solid, solid, clear);
		dl->AddRectFilledMultiColor({ xm, y0 }, { x1, y1 }, solid, clear, clear, solid);
	}

	// Icon badge + title
	static void draw_title(const Request& req, const ImVec4& acc, const float s)
	{
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float icon = k_icon * s;

		const ImVec2 p = ImGui::GetCursorScreenPos();
		const ImVec2 c = { p.x + icon * 0.5f, p.y + icon * 0.5f };
		dl->AddCircleFilled(c, icon * 0.5f, u32(acc, 0.14f), 40);
		dl->AddCircle(c, icon * 0.5f, u32(acc, 0.35f), 40, 1.f);
		draw_icon(dl, c, 10.f * s, req.severity, u32(acc, 1.f));

		const float fs = ImGui::GetFontSize() * 1.25f;
		dl->AddText(ImGui::GetFont(), fs, { p.x + icon + 14.f * s, p.y + (icon - fs) * 0.5f },
			IM_COL32(236, 239, 248, 255), req.title.c_str());
		ImGui::Dummy({ 1.f, icon });
	}

	static void draw_message(const Request& req)
	{
		ImGui::PushStyleColor(ImGuiCol_Text, { 0.70f, 0.73f, 0.80f, 1.f });
		ImGui::PushTextWrapPos(0.f);
		ImGui::TextUnformatted(req.message.c_str());
		ImGui::PopTextWrapPos();
		ImGui::PopStyleColor();
	}

	static void draw_separator()
	{
		ImGui::Spacing();
		ImGui::PushStyleColor(ImGuiCol_Separator, { 1.f, 1.f, 1.f, 0.07f });
		ImGui::Separator();
		ImGui::PopStyleColor();
	}

	// Buttons, right-aligned: [Cancel] [Continue]
	static Result draw_buttons(const Request& req, const ImVec4& acc, const float s)
	{
		const bool danger = req.severity == Severity::Danger;
		const ImVec2 size = { k_button_w * s, k_button_h * s };
		const ImGuiStyle& st = ImGui::GetStyle();
		Result result = Result::None;

		ImGui::SetCursorPosX(ImGui::GetWindowWidth() - st.WindowPadding.x - size.x * 2.f - st.ItemSpacing.x);

		ImGui::PushStyleColor(ImGuiCol_Button, { 0.18f, 0.19f, 0.23f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, { 0.24f, 0.25f, 0.30f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, { 0.30f, 0.31f, 0.37f, 1.f });
		if (ImGui::Button((req.cancel_label + "##wp_cancel").c_str(), size))
			result = Result::Cancel;
		if (danger) ImGui::SetItemDefaultFocus();
		ImGui::PopStyleColor(3);

		ImGui::SameLine();

		ImGui::PushStyleColor(ImGuiCol_Button, { acc.x * 0.62f, acc.y * 0.62f, acc.z * 0.62f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, { acc.x * 0.80f, acc.y * 0.80f, acc.z * 0.80f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, { acc.x * 0.95f, acc.y * 0.95f, acc.z * 0.95f, 1.f });
		if (ImGui::Button((req.continue_label + "##wp_continue").c_str(), size))
			result = Result::Continue;
		if (!danger) ImGui::SetItemDefaultFocus();
		ImGui::PopStyleColor(3);

		return result;
	}

	// Esc = cancel, Enter = continue (never for Danger)
	static Result read_keyboard(const Request& req, const float age)
	{
		if (age <= k_key_grace)
			return Result::None;
		if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
			return Result::Cancel;
		if (req.severity != Severity::Danger && ImGui::IsKeyPressed(ImGuiKey_Enter, false))
			return Result::Continue;
		return Result::None;
	}

	// ── Helpers ──────────────────────────────────────────────────────────

	static ImVec4 accent(const Severity sev)
	{
		switch (sev)
		{
		case Severity::Info:    return { 0.35f, 0.65f, 1.00f, 1.f };
		case Severity::Danger:  return { 1.00f, 0.38f, 0.38f, 1.f };
		default:                return { 1.00f, 0.72f, 0.25f, 1.f };
		}
	}

	static ImU32 u32(const ImVec4& c, const float a)
	{
		return ImGui::ColorConvertFloat4ToU32({ c.x, c.y, c.z, a });
	}

	// Info: "i" in a circle. Warning: "!" in a triangle. Danger: "!" in a circle.
	static void draw_icon(ImDrawList* dl, const ImVec2 c, const float r, const Severity sev, const ImU32 col)
	{
		const float th = 2.4f * ui::scale(), dot = 1.7f * ui::scale();
		switch (sev)
		{
		case Severity::Info:
			dl->AddCircle(c, r, col, 28, th * 0.8f);
			dl->AddCircleFilled({ c.x, c.y - r * 0.42f }, dot, col, 10);
			dl->AddLine({ c.x, c.y - r * 0.10f }, { c.x, c.y + r * 0.45f }, col, th);
			break;
		case Severity::Warning:
			dl->AddTriangle({ c.x, c.y - r }, { c.x - r * 1.05f, c.y + r * 0.8f }, { c.x + r * 1.05f, c.y + r * 0.8f },
				col, th * 0.8f);
			dl->AddLine({ c.x, c.y - r * 0.30f }, { c.x, c.y + r * 0.20f }, col, th);
			dl->AddCircleFilled({ c.x, c.y + r * 0.52f }, dot, col, 10);
			break;
		case Severity::Danger:
			dl->AddCircle(c, r, col, 28, th * 0.8f);
			dl->AddLine({ c.x, c.y - r * 0.50f }, { c.x, c.y + r * 0.10f }, col, th);
			dl->AddCircleFilled({ c.x, c.y + r * 0.45f }, dot, col, 10);
			break;
		}
	}

	std::deque<Request> m_queue_;
	bool   m_opened_ = false;
	double m_open_time_ = 0.0;
};