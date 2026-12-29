#pragma once

class QApplication;

namespace wm {

/// Colour scheme of the application: navy frame, light blue-grey pages, white cards, blue for what can be clicked or is selected.
/// Green, yellow and red are left to states (OK, partly, error) and are not used for decoration.
namespace theme {
inline constexpr const char* kNavy = "#14284b";        ///< sidebar, status bar, headings
inline constexpr const char* kAccent = "#1f6fd6";      ///< main buttons, selection
inline constexpr const char* kPage = "#edf2f9";        ///< background of the pages
inline constexpr const char* kCard = "#ffffff";        ///< tiles, tables, input fields
inline constexpr const char* kBorder = "#c3d0e2";
inline constexpr const char* kHover = "#e3eefc";
inline constexpr const char* kViewDark = "#0d1829";    ///< behind point clouds and camera images
}  // namespace theme

/// Same look on every computer, also when the desktop uses a dark theme.
/// A button with the property "primary" is filled with the accent colour.
void applyTheme(QApplication& app);

}  // namespace wm
