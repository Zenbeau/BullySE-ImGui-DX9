# ImGui Misc Tab and Appearance Customization Handoff

## Purpose

Use this handoff to reproduce the BullySE trainer's **Misc** tab organization, runtime font sizing, and grouped menu-color customization in another Dear ImGui project.

This is an implementation specification, not a request to copy game-specific addresses or hooks. Preserve the destination project's existing behavior, visual identity, input handling, sounds, and persistence conventions wherever they differ.

## Ready-to-paste request

> Add a rightmost tab named `Misc`. Move the existing miscellaneous/game-wide controls into it without changing their underlying cheat behavior or hotkeys. Put the gameplay controls first, then a blank line, then general menu settings. Move the existing font-size combo into this bottom settings area. Add live grouped menu-color customization beneath the font combo using hue-wheel color pickers for Accent, Text, Dark Controls, Hover Controls, and Window Background, plus a 0–90% Menu Transparency slider. Do not expose every ImGui style color separately; map related style colors to these five semantic groups and derive darker/lighter variants with brightness multipliers. Add Save Color Scheme and Load Color Scheme buttons on the same row, with Restore Original Color Scheme directly below them. Scale widths and other fixed dimensions using `currentFontSize / baseFontSize`. Keep the project's custom click sound on the combo and buttons, but do not play a sound continuously while dragging the transparency slider or color controls. Apply changes live. Persist the active font, active colors, transparency, and saved color-scheme slot in one `imgui_config.txt` file, load it at startup, save edits after interaction ends, and save again during shutdown. Keep the original hard-coded palette separate so Restore Original always restores the developer's original colors rather than the user's saved slot. Build and test after implementation, and tell me exactly which files and sections changed.

## Required Misc-tab layout

The tab must be the rightmost item in the existing tab bar. In the BullySE project, the order is:

1. Classroom Cheats
   - Freeze English Class Timer
   - Freeze Biology Class Timer
   - Freeze Geography Class Timer
   - Freeze Math Class Timer
   - Music Class Ez Progress %
2. Freeze Game Clock
3. Reverse Time button
4. Fast Forward Time button
5. No HUD
6. Blank line
7. Custom FPS Limit and its help marker/input/readout
8. Blank line
9. Font-size combo
10. Menu Colors tree

The destination project can substitute its own existing miscellaneous features, but should retain the principle: gameplay controls first, reusable menu settings at the bottom.

Do not duplicate controls in their old tabs. Move only their UI rendering code; retain the existing state variables, hooks, hotkey handlers, and cleanup logic unless relocation genuinely requires a reference change.

## Font behavior

Use one manager/object as the owner of both font and appearance configuration. The BullySE implementation calls it `FontManager`.

Font choices:

| Combo item | Pixel size |
|---|---:|
| x1 | 15 |
| x2 | 25 |
| x3 | 35 |
| x4 | 45 |
| x5 | 55 |

Default selection is `x3`/35 px. The layout scale is:

```cpp
const float scale = currentFontSize / 35.0f;
```

Every fixed UI dimension introduced by these controls must use this scale, including combo width, slider width, and button widths. Text and standard frame height already follow the active ImGui font.

When the combo changes:

1. Save the new selection.
2. Mark the font atlas for rebuilding.
3. Play the project's normal button/selection sound once.
4. On the next render, invalidate the renderer's ImGui device objects, clear/rebuild the font atlas at the selected size, recreate device objects, and clear the update flag.

For the DX9 backend, the relevant sequence is:

```cpp
ImGui_ImplDX9_InvalidateDeviceObjects();
io.Fonts->Clear();
io.Fonts->AddFontFromMemoryTTF(..., selectedPixelSize, ...);
ImGui_ImplDX9_CreateDeviceObjects();
```

Retain a default-font fallback if the embedded font cannot be loaded. Adapt the invalidate/recreate calls when the destination project uses a different renderer backend.

## Semantic color groups

Store five user-editable RGB colors. Alpha is controlled separately by the transparency setting.

| Group | Original BullySE value | Intended use |
|---|---|---|
| Accent | `(222, 0, 0)` | check marks, active tabs/buttons/headers, slider grabs, resize grip |
| Text | `(255, 255, 255)` | regular content text and title treatment |
| Dark Controls | `(60, 60, 60)` | inactive controls and darker active states |
| Hover Controls | `(90, 90, 90)` | hovered buttons, frames, resize grips |
| Window Background | `(0, 0, 0)` | main window background |

Represent them as normalized `ImVec4` values. The five color editors should use:

```cpp
ImGuiColorEditFlags_PickerHueWheel | ImGuiColorEditFlags_NoInputs
```

This provides a color wheel without numeric component input boxes and applies edits live.

## Derived shades and style mapping

Use a helper that adjusts RGB brightness while supplying an explicit alpha:

```cpp
static ImVec4 ScaledMenuColor(const ImVec4& color, float brightness, float alpha)
{
    return ImVec4(
        std::clamp(color.x * brightness, 0.0f, 1.0f),
        std::clamp(color.y * brightness, 0.0f, 1.0f),
        std::clamp(color.z * brightness, 0.0f, 1.0f),
        alpha);
}
```

The BullySE mapping is:

| ImGui style entry | Source group | Brightness | Alpha |
|---|---|---:|---:|
| `ImGuiCol_Text` | Text | 1.00 | 1.00 |
| `ImGuiCol_WindowBg` | Window Background | 1.00 | `1 - transparency` |
| `ImGuiCol_CheckMark` | Accent | 1.00 | 1.00 |
| `ImGuiCol_FrameBg` | Dark Controls | 1.33 | 170/255 |
| `ImGuiCol_FrameBgActive` | Dark Controls | 0.67 | 1.00 |
| `ImGuiCol_FrameBgHovered` | Hover Controls | 1.11 | 1.00 |
| `ImGuiCol_SliderGrab` | Accent | 0.60 | 220/255 |
| `ImGuiCol_SliderGrabActive` | Accent | 0.60 | 1.00 |
| `ImGuiCol_TextSelectedBg` | Accent | 0.60 | 1.00 |
| `ImGuiCol_Tab` | Dark Controls | 1.17 | 200/255 |
| `ImGuiCol_TabActive` | Accent | 0.90 | 180/255 |
| `ImGuiCol_TabHovered` | Accent | 0.60 | 130/255 |
| `ImGuiCol_Button` | Dark Controls | 1.00 | 200/255 |
| `ImGuiCol_ButtonActive` | Accent | 0.90 | 180/255 |
| `ImGuiCol_ButtonHovered` | Hover Controls | 1.00 | 1.00 |
| `ImGuiCol_Header` | Dark Controls | 0.77 | 200/255 |
| `ImGuiCol_HeaderActive` | Accent | 0.90 | 180/255 |
| `ImGuiCol_HeaderHovered` | Accent | 0.60 | 130/255 |
| `ImGuiCol_ResizeGrip` | Accent | 0.60 | 180/255 |
| `ImGuiCol_ResizeGripActive` | Dark Controls | 1.00 | 180/255 |
| `ImGuiCol_ResizeGripHovered` | Hover Controls | 1.00 | 180/255 |

The title background in this project uses the Text group at alpha `180/255`; adapt that choice if it is not appropriate for the destination theme.

Push the style colors before rendering the affected menu and pop exactly the number pushed on every execution path. Prefer a small RAII style guard or a structurally simple push/render/pop block to prevent stack mismatches.

## Transparency

Store transparency as a normalized float:

```cpp
float menuTransparency = 45.0f / 255.0f;
```

The UI presents it as an integer percentage from 0 to 90:

```cpp
int percent = static_cast<int>((menuTransparency * 100.0f) + 0.5f);
ImGui::SetNextItemWidth(400.0f * scale);
if (ImGui::SliderInt("Menu Transparency", &percent, 0, 90, "%d%%"))
    menuTransparency = percent / 100.0f;
```

Interpret 0% as opaque and 90% as highly transparent. Apply it as `WindowBg alpha = 1.0f - menuTransparency`. The 90% cap prevents the menu from becoming completely invisible.

Do not play the click sound during slider increments.

## Save, load, and restore controls

Inside a `Menu Colors` tree node, render:

- five color editors
- the transparency slider
- `Save Color Scheme` and `Load Color Scheme` on the same line
- `Restore Original Color Scheme` beneath them

Sizing:

```cpp
const float buttonSpacing = ImGui::GetStyle().ItemSpacing.x;
const float buttonWidth = 250.0f * scale;

ImGui::Button("Save Color Scheme", ImVec2(buttonWidth, 0.0f));
ImGui::SameLine();
ImGui::Button("Load Color Scheme", ImVec2(buttonWidth, 0.0f));
ImGui::Button(
    "Restore Original Color Scheme",
    ImVec2((buttonWidth * 2.0f) + buttonSpacing, 0.0f));
```

Button semantics:

- **Save Color Scheme:** copy all five active colors and transparency into a separate saved-slot set, mark that slot present, persist the file, and play the normal click sound once.
- **Load Color Scheme:** copy the saved slot into the active values, persist the now-active state, and play the normal click sound once.
- **Restore Original Color Scheme:** set active values to the hard-coded original palette and default transparency, persist them, and play the normal click sound once. Do **not** overwrite the user's saved slot.

This distinction is important: Load means “load my saved custom preset”; Restore means “return to the developer's original visual scheme.”

## Persistence contract

Use `imgui_config.txt` in the game's/current executable folder, matching the existing font configuration file. Persist both the current state and the saved custom slot:

```text
FontIndex=2
AccentColor=0.870588,0,0
TextColor=1,1,1
DarkNeutralColor=0.235294,0.235294,0.235294
HoverNeutralColor=0.352941,0.352941,0.352941
WindowBackgroundColor=0,0,0
MenuTransparency=0.176471
HasSavedColorScheme=1
SavedAccentColor=0.870588,0,0
SavedTextColor=1,1,1
SavedDarkNeutralColor=0.235294,0.235294,0.235294
SavedHoverNeutralColor=0.352941,0.352941,0.352941
SavedWindowBackgroundColor=0,0,0
SavedMenuTransparency=0.176471
```

Parsing requirements:

- Ignore unknown or malformed lines.
- Clamp `FontIndex` to the valid combo range.
- Clamp RGB components to `[0, 1]`.
- Clamp transparency to `[0, 0.90]`.
- Catch numeric conversion failures rather than crashing during injection/startup.
- If an older config has active colors but no saved-slot marker, initialize the saved slot from the active colors for backward compatibility.

Save timing:

- immediately after a font selection
- when a color editor or transparency slider reports `ImGui::IsItemDeactivatedAfterEdit()`
- immediately after Save, Load, or Restore is pressed
- once during DLL/menu shutdown as a final safeguard

Saving on deactivation preserves live preview while avoiding disk writes on every slider/color-wheel increment.

Required standard-library headers are typically:

```cpp
#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
```

## Suggested manager interface

```cpp
class FontManager {
public:
    FontManager() noexcept;
    void LoadFont(ImGuiIO& io) noexcept;
    void UpdateFont(ImGuiIO& io) noexcept;
    void FontCombo() noexcept;
    void ColorControls() noexcept;
    void SaveConfiguration() const;

    float GetCurrentFontSize() const noexcept;
    const ImVec4& GetAccentColor() const noexcept;
    const ImVec4& GetTextColor() const noexcept;
    const ImVec4& GetDarkNeutralColor() const noexcept;
    const ImVec4& GetHoverNeutralColor() const noexcept;
    const ImVec4& GetWindowBackgroundColor() const noexcept;
    float GetMenuTransparency() const noexcept;

private:
    int selectedIndex = 2;
    bool fontNeedsUpdate = false;

    // Active appearance state.
    ImVec4 accentColor;
    ImVec4 textColor;
    ImVec4 darkNeutralColor;
    ImVec4 hoverNeutralColor;
    ImVec4 windowBackgroundColor;
    float menuTransparency;

    // Independent user preset slot.
    ImVec4 savedAccentColor;
    ImVec4 savedTextColor;
    ImVec4 savedDarkNeutralColor;
    ImVec4 savedHoverNeutralColor;
    ImVec4 savedWindowBackgroundColor;
    float savedMenuTransparency;
    bool hasSavedColorScheme = false;

    float GetFontSizeFromIndex(int index) const noexcept;
    void SaveSettings() const;
    void LoadSettings() noexcept;
    static bool ParseColor(const std::string&, ImVec4&) noexcept;
};
```

The manager can be renamed in another project. The important part is keeping active colors, the user-saved slot, and immutable original defaults conceptually separate.

## Integration sequence

1. Locate the existing tab bar, font setup, per-frame render function, renderer backend, shutdown/uninject path, sound helper, and config code.
2. Add or extend the configuration manager without deleting project-specific font-loading logic.
3. Load configuration before the first font atlas build.
4. Rebuild the font atlas only after the combo changes.
5. Apply semantic style colors every frame around the menu render.
6. Add the Misc tab last and move the existing UI blocks into it.
7. Add the font combo and color controls at the bottom of Misc.
8. Add final configuration saving to the existing orderly shutdown path.
9. Build with the destination project's normal release configuration.
10. Test all acceptance cases below.

## Acceptance checklist

- Misc is the rightmost tab.
- Moved cheats retain their original hooks, hotkeys, sounds, and behavior.
- Font controls appear only in Misc and update without restarting.
- Combo, slider, and button widths scale correctly at every font size.
- All five color groups update the corresponding menu elements live.
- Transparency updates live and never makes the menu fully invisible.
- The slider and color wheel do not spam the button sound while dragging.
- Save and Load share one row; Restore spans the row below.
- Save/Load/Restore buttons play the project's normal click sound once.
- Restore returns to the original hard-coded palette without erasing the saved custom preset.
- Active appearance survives unloading/restarting through `imgui_config.txt`.
- An older font-only config still loads safely.
- Style push/pop counts remain balanced.
- The destination builds with no new warnings or errors.

## Original BullySE reference

The working implementation was introduced in Git commit `7f2da7d` (`Add vehicle, time, FPS, and menu customization improvements`). In the current BullySE source, the main reference points are:

- `src/gui.cpp`: `FontManager`, configuration parsing/saving, font rebuilding, and `ColorControls`
- `src/gui.cpp`: `ScaledMenuColor` and the style-color mapping in `gui::Render`
- `src/gui.cpp`: the rightmost `Misc` tab and its layout
- `src/gui.cpp`: `gui::SetupMenu` for initial font loading
- `src/gui.cpp`: `gui::Destroy` for final configuration saving
- `src/gui.h`: the existing gameplay states/functions used by controls moved into Misc

Game-specific cheat implementations, memory addresses, and hooks are intentionally outside this handoff. They should not be copied to another game or project.
