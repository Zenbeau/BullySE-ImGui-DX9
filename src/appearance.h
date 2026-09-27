#pragma once

class FontManager {
public:
	FontManager() noexcept;
	void LoadFont(ImGuiIO& io) noexcept;
	void UpdateFont(ImGuiIO& io) noexcept;
	void FontCombo() noexcept;
	void ColorControls() noexcept;
	void SaveConfiguration() const { SaveSettings(); }
	bool IsFpsLimitEnabled() const noexcept { return fpsLimitEnabled; }
	int GetFpsLimit() const noexcept { return fpsLimit; }
	void SetFpsLimit(bool enabled, int limit) {
		fpsLimitEnabled = enabled;
		fpsLimit = limit <= 0 ? 0 : std::clamp(limit, 10, 1000);
		SaveSettings();
	}
	float GetCurrentFontSize() const noexcept;
	const ImVec4& GetAccentColor() const noexcept { return accent_color; }
	const ImVec4& GetTextColor() const noexcept { return text_color; }
	const ImVec4& GetDarkNeutralColor() const noexcept { return dark_neutral_color; }
	const ImVec4& GetHoverNeutralColor() const noexcept { return hover_neutral_color; }
	const ImVec4& GetWindowBackgroundColor() const noexcept { return window_background_color; }
	float GetMenuTransparency() const noexcept { return menu_transparency; }

private:
	int selected_index{};
	bool font_needs_update{ false };
	bool fpsLimitEnabled{ false };
	int fpsLimit{ 60 };
	ImVec4 accent_color{ 222.0f / 255.0f, 0.0f, 0.0f, 1.0f };
	ImVec4 text_color{ 1.0f, 1.0f, 1.0f, 1.0f };
	ImVec4 dark_neutral_color{ 60.0f / 255.0f, 60.0f / 255.0f, 60.0f / 255.0f, 1.0f };
	ImVec4 hover_neutral_color{ 90.0f / 255.0f, 90.0f / 255.0f, 90.0f / 255.0f, 1.0f };
	ImVec4 window_background_color{ 0.0f, 0.0f, 0.0f, 1.0f };
	float menu_transparency{ 45.0f / 255.0f };

	ImVec4 saved_accent_color{ accent_color };
	ImVec4 saved_text_color{ text_color };
	ImVec4 saved_dark_neutral_color{ dark_neutral_color };
	ImVec4 saved_hover_neutral_color{ hover_neutral_color };
	ImVec4 saved_window_background_color{ window_background_color };
	float saved_menu_transparency{ menu_transparency };
	bool has_saved_color_scheme{ false };

	float GetFontSizeFromIndex(int index) const noexcept;
	void SaveSettings() const;
	void LoadSettings() noexcept;
	static bool ParseColor(const std::string& value, ImVec4& color) noexcept;
};

static FontManager fontManager;

FontManager::FontManager() noexcept {
	selected_index = 2;
	LoadSettings();
}

float FontManager::GetFontSizeFromIndex(int index) const noexcept {
	switch (index)
	{
	case 0: return 15.0f;
	case 1: return 25.0f;
	case 2: return 35.0f;
	case 3: return 45.0f;
	case 4: return 55.0f;
	default: return 35.0f;
	}
}

float FontManager::GetCurrentFontSize() const noexcept {
	return GetFontSizeFromIndex(selected_index);
}

void FontManager::SaveSettings() const {
	std::ofstream file("imgui_config.txt");
	if (!file)
		return;

	file << "FontIndex=" << selected_index << "\n";
	file << "FpsLimitEnabled=" << (fpsLimitEnabled ? 1 : 0) << "\n";
	file << "FpsLimit=" << fpsLimit << "\n";
	file << "AccentColor=" << accent_color.x << ',' << accent_color.y << ',' << accent_color.z << "\n";
	file << "TextColor=" << text_color.x << ',' << text_color.y << ',' << text_color.z << "\n";
	file << "DarkNeutralColor=" << dark_neutral_color.x << ',' << dark_neutral_color.y << ',' << dark_neutral_color.z << "\n";
	file << "HoverNeutralColor=" << hover_neutral_color.x << ',' << hover_neutral_color.y << ',' << hover_neutral_color.z << "\n";
	file << "WindowBackgroundColor=" << window_background_color.x << ',' << window_background_color.y << ',' << window_background_color.z << "\n";
	file << "MenuTransparency=" << menu_transparency << "\n";
	file << "HasSavedColorScheme=" << (has_saved_color_scheme ? 1 : 0) << "\n";
	file << "SavedAccentColor=" << saved_accent_color.x << ',' << saved_accent_color.y << ',' << saved_accent_color.z << "\n";
	file << "SavedTextColor=" << saved_text_color.x << ',' << saved_text_color.y << ',' << saved_text_color.z << "\n";
	file << "SavedDarkNeutralColor=" << saved_dark_neutral_color.x << ',' << saved_dark_neutral_color.y << ',' << saved_dark_neutral_color.z << "\n";
	file << "SavedHoverNeutralColor=" << saved_hover_neutral_color.x << ',' << saved_hover_neutral_color.y << ',' << saved_hover_neutral_color.z << "\n";
	file << "SavedWindowBackgroundColor=" << saved_window_background_color.x << ',' << saved_window_background_color.y << ',' << saved_window_background_color.z << "\n";
	file << "SavedMenuTransparency=" << saved_menu_transparency << "\n";
}

bool FontManager::ParseColor(const std::string& value, ImVec4& color) noexcept {
	std::istringstream stream(value);
	float red = 0.0f;
	float green = 0.0f;
	float blue = 0.0f;
	char comma1 = 0;
	char comma2 = 0;
	if (!(stream >> red >> comma1 >> green >> comma2 >> blue) || comma1 != ',' || comma2 != ',')
		return false;

	color.x = std::clamp(red, 0.0f, 1.0f);
	color.y = std::clamp(green, 0.0f, 1.0f);
	color.z = std::clamp(blue, 0.0f, 1.0f);
	color.w = 1.0f;
	return true;
}

void FontManager::LoadSettings() noexcept {
	std::ifstream file("imgui_config.txt");
	std::string line;

	while (std::getline(file, line)) {
		const size_t separator = line.find('=');
		if (separator == std::string::npos)
			continue;

		const std::string key = line.substr(0, separator);
		const std::string value = line.substr(separator + 1);
		if (key == "FontIndex") {
			try {
				selected_index = std::clamp(std::stoi(value), 0, 4);
			}
			catch (...) {}
		}
		else if (key == "FpsLimitEnabled") fpsLimitEnabled = value == "1";
		else if (key == "FpsLimit") {
			try {
				const int parsed = std::stoi(value);
				fpsLimit = parsed <= 0 ? 0 : std::clamp(parsed, 10, 1000);
			}
			catch (...) {}
		}
		else if (key == "AccentColor") ParseColor(value, accent_color);
		else if (key == "TextColor") ParseColor(value, text_color);
		else if (key == "DarkNeutralColor") ParseColor(value, dark_neutral_color);
		else if (key == "HoverNeutralColor") ParseColor(value, hover_neutral_color);
		else if (key == "WindowBackgroundColor") ParseColor(value, window_background_color);
		else if (key == "MenuTransparency") {
			try { menu_transparency = std::clamp(std::stof(value), 0.0f, 0.90f); }
			catch (...) {}
		}
		else if (key == "HasSavedColorScheme") has_saved_color_scheme = value == "1";
		else if (key == "SavedAccentColor") ParseColor(value, saved_accent_color);
		else if (key == "SavedTextColor") ParseColor(value, saved_text_color);
		else if (key == "SavedDarkNeutralColor") ParseColor(value, saved_dark_neutral_color);
		else if (key == "SavedHoverNeutralColor") ParseColor(value, saved_hover_neutral_color);
		else if (key == "SavedWindowBackgroundColor") ParseColor(value, saved_window_background_color);
		else if (key == "SavedMenuTransparency") {
			try { saved_menu_transparency = std::clamp(std::stof(value), 0.0f, 0.90f); }
			catch (...) {}
		}
	}

	// Older config files did not contain a separate saved color scheme. Treat
	// their current colors as the initial saved scheme for backward compatibility.
	if (!has_saved_color_scheme)
	{
		saved_accent_color = accent_color;
		saved_text_color = text_color;
		saved_dark_neutral_color = dark_neutral_color;
		saved_hover_neutral_color = hover_neutral_color;
		saved_window_background_color = window_background_color;
		saved_menu_transparency = menu_transparency;
		has_saved_color_scheme = true;
	}
}

void FontManager::LoadFont(ImGuiIO& io) noexcept {
	float initial_font_size = GetFontSizeFromIndex(selected_index);

	ImFontConfig font_cfg;
	font_cfg.FontDataOwnedByAtlas = false;

	if (!io.Fonts->AddFontFromMemoryTTF(
			nameFont,
			nameFontSize,
			initial_font_size,
			&font_cfg)) {
		io.Fonts->AddFontDefault();  // fallback to default font if chosen memory font fails
	}
}

void FontManager::UpdateFont(ImGuiIO& io) noexcept {
	if (!font_needs_update) return;

	ImGui_ImplDX9_InvalidateDeviceObjects();
	io.Fonts->Clear();

	float size = GetFontSizeFromIndex(selected_index);

	ImFontConfig font_cfg;
	font_cfg.FontDataOwnedByAtlas = false;

	if (!io.Fonts->AddFontFromMemoryTTF(
			nameFont,
			nameFontSize,
			size,
			&font_cfg)) {
		io.Fonts->AddFontDefault();  // fallback
	}

	ImGui_ImplDX9_CreateDeviceObjects();
	font_needs_update = false;
}

void FontManager::FontCombo() noexcept {
	static const char* items[] = { "x1", "x2", "x3", "x4", "x5" };

	float current_font_size = GetFontSizeFromIndex(selected_index);
	float scale = current_font_size / 35.0f;

	ImGui::SetNextItemWidth(200.0f * scale);

	if (ImGui::Combo("Select a font size", &selected_index, items, IM_ARRAYSIZE(items))) {
		SaveSettings();
		font_needs_update = true;

		PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
	}
}

void FontManager::ColorControls() noexcept {
	if (!ImGui::TreeNode("Menu Colors"))
		return;

	const float scale = GetCurrentFontSize() / 35.0f;
	const ImGuiColorEditFlags colorFlags =
		ImGuiColorEditFlags_PickerHueWheel | ImGuiColorEditFlags_NoInputs;
	bool saveSettings = false;

	ImGui::ColorEdit3("Accent", &accent_color.x, colorFlags);
	saveSettings |= ImGui::IsItemDeactivatedAfterEdit();
	ImGui::ColorEdit3("Text", &text_color.x, colorFlags);
	saveSettings |= ImGui::IsItemDeactivatedAfterEdit();
	ImGui::ColorEdit3("Dark Controls", &dark_neutral_color.x, colorFlags);
	saveSettings |= ImGui::IsItemDeactivatedAfterEdit();
	ImGui::ColorEdit3("Hover Controls", &hover_neutral_color.x, colorFlags);
	saveSettings |= ImGui::IsItemDeactivatedAfterEdit();
	ImGui::ColorEdit3("Window Background", &window_background_color.x, colorFlags);
	saveSettings |= ImGui::IsItemDeactivatedAfterEdit();
	int transparencyPercent = static_cast<int>((menu_transparency * 100.0f) + 0.5f);
	ImGui::SetNextItemWidth(400.0f * scale);
	if (ImGui::SliderInt("Menu Transparency", &transparencyPercent, 0, 90, "%d%%"))
		menu_transparency = transparencyPercent / 100.0f;
	saveSettings |= ImGui::IsItemDeactivatedAfterEdit();

	const float buttonSpacing = ImGui::GetStyle().ItemSpacing.x;
	const float buttonWidth = 250.0f * scale;
	if (ImGui::Button("Save Color Scheme", ImVec2(buttonWidth, 0.0f)))
	{
		saved_accent_color = accent_color;
		saved_text_color = text_color;
		saved_dark_neutral_color = dark_neutral_color;
		saved_hover_neutral_color = hover_neutral_color;
		saved_window_background_color = window_background_color;
		saved_menu_transparency = menu_transparency;
		has_saved_color_scheme = true;
		saveSettings = true;
		PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
	}
	ImGui::SameLine();
	if (ImGui::Button("Load Color Scheme", ImVec2(buttonWidth, 0.0f)))
	{
		accent_color = saved_accent_color;
		text_color = saved_text_color;
		dark_neutral_color = saved_dark_neutral_color;
		hover_neutral_color = saved_hover_neutral_color;
		window_background_color = saved_window_background_color;
		menu_transparency = saved_menu_transparency;
		saveSettings = true;
		PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
	}

	if (ImGui::Button("Restore Original Color Scheme", ImVec2((buttonWidth * 2.0f) + buttonSpacing, 0.0f)))
	{
		accent_color = { 222.0f / 255.0f, 0.0f, 0.0f, 1.0f };
		text_color = { 1.0f, 1.0f, 1.0f, 1.0f };
		dark_neutral_color = { 60.0f / 255.0f, 60.0f / 255.0f, 60.0f / 255.0f, 1.0f };
		hover_neutral_color = { 90.0f / 255.0f, 90.0f / 255.0f, 90.0f / 255.0f, 1.0f };
		window_background_color = { 0.0f, 0.0f, 0.0f, 1.0f };
		menu_transparency = 45.0f / 255.0f;
		saveSettings = true;
		PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
	}

	if (saveSettings)
		SaveSettings();

	ImGui::TreePop();
}

static ImVec4 ScaledMenuColor(const ImVec4& color, float brightness, float alpha)
{
	return ImVec4(
		std::clamp(color.x * brightness, 0.0f, 1.0f),
		std::clamp(color.y * brightness, 0.0f, 1.0f),
		std::clamp(color.z * brightness, 0.0f, 1.0f),
		alpha);
}

