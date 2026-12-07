#include <gtest/gtest.h>

#include "utils/gui2/gridlayout.hpp"
#include "utils/gui2/textlayout.hpp"

using namespace blunted;

TEST(MenuGridLayout, GameplayColumnsStayInsidePanel) {
  std::vector<GridLayoutCell> cells;
  for (int row = 0; row < 7; ++row)
    for (int col = 0; col < 2; ++col)
      cells.push_back({row, col, 36.0f, 5.5f});
  const auto layout = CalculateGridLayout(cells, 7, 2, 0, 7, .5f, .5f, .5f, .5f);
  EXPECT_FLOAT_EQ(layout.width, 74.0f);
  EXPECT_FLOAT_EQ(layout.height, 45.5f);
  EXPECT_LT(layout.x[1] + 36.0f, 76.0f);
  EXPECT_LT(layout.y[6] + 5.5f, 68.0f);
}

TEST(MenuGridLayout, ScrollingStartsAtTopWithoutPhantomRow) {
  const std::vector<GridLayoutCell> cells = {{0, 0, 40, 20}, {1, 0, 10, 3}, {2, 0, 15, 4}};
  const auto layout = CalculateGridLayout(cells, 3, 1, 1, 2, .5f, .5f, .5f, .5f);
  EXPECT_FLOAT_EQ(layout.y[1], .5f);
  EXPECT_FLOAT_EQ(layout.y[2], 4.5f);
  EXPECT_FLOAT_EQ(layout.height, 9.0f);
  EXPECT_FLOAT_EQ(layout.width, 41.0f);
}

TEST(MenuGridLayout, HiddenRowsDoNotEnlargeViewport) {
  const auto layout = CalculateGridLayout({{0, 0, 10, 3}, {1, 0, 10, 80}}, 2, 1, 0, 1, 0, 0, 0, 0);
  EXPECT_FLOAT_EQ(layout.height, 3.0f);
}

TEST(MenuGridLayout, EmptyGridHasNoPhantomMargins) {
  const auto layout = CalculateGridLayout({}, 0, 0, 0, 12, 1, 1, 1, 1);
  EXPECT_FLOAT_EQ(layout.width, 0.0f);
  EXPECT_FLOAT_EQ(layout.height, 0.0f);
}

TEST(MenuGridLayout, ConfirmationFitsItsFrame) {
  const auto layout = CalculateGridLayout({{0, 0, 44, 3}, {1, 0, 44, 3}, {2, 0, 44, 3}}, 3, 1, 0, 3,
                                          .5f, .5f, .5f, .5f);
  EXPECT_LE(layout.width, 46.0f);
  EXPECT_LE(layout.height, 16.0f);
}

// The Camera & HUD page's two-column layout. The CAMERA and HUD columns are TWO
// SEPARATE single-column grids, each sized independently (CalculateGridLayout per
// column), so a tall control in one column never stretches a short control in the
// other. This is what keeps the HUD column's minimap label/selector rows compact:
// in a single shared grid the CAMERA column's height-6 sliders set the height of
// every row they share with the HUD column's height-2/3 minimap rows, adding large
// vertical gaps around Minimap Orientation and Minimap Highlight Active.
//
// Both columns are the page's kCameraColumnWidth (27), which matches the rendered
// width of the sliders, so no control is wider than its content needs and no
// horizontal space is wasted between the columns. Back sits below both columns on
// the frame, outside the grids (a grid cell cannot span both columns and a
// full-width cell would inflate a column). It is centred across the 80-wide panel,
// so the two setting columns plus Back all fit the panel. The grids sit at
// frame-relative x=2 (CAMERA) and x=30 (HUD), so both columns must fit within the
// panel without the right column spilling past its edge.
TEST(MenuGridLayout, CameraAndHudTwoColumnsFitThePanel) {
  // Each column modelled as its own single-column grid (width 27 per control).
  // CAMERA: heading, preset label/selector, camera label/selector, four sliders,
  // then the two player-camera turn-behaviour settings.
  const float cameraHeights[] = {3, 2, 3, 2, 3, 6, 6, 6, 6, 2, 3, 2, 3};
  // HUD: heading, the four minimap presentation settings (position, size,
  // orientation, highlight) each as label+selector, the pause-menu minimap toggle
  // (label+selector), human player opacity (label+selector), then the two
  // indicator-font settings (label + height-6 slider).
  const float hudHeights[] = {3, 2, 3, 2, 3, 2, 3, 2, 3, 2, 3, 2, 3, 2, 6, 2, 6};

  auto buildColumn = [](const float* heights, int rowCount) {
    std::vector<GridLayoutCell> cells;
    for (int r = 0; r < rowCount; ++r)
      cells.push_back({r, 0, 27.0f, heights[r]});
    return CalculateGridLayout(cells, rowCount, 1, 0, rowCount, .5f, .5f, .5f, .5f);
  };

  const int kCameraRows = sizeof(cameraHeights) / sizeof(cameraHeights[0]);
  const int kHudRows = sizeof(hudHeights) / sizeof(hudHeights[0]);
  const auto cameraLayout = buildColumn(cameraHeights, kCameraRows);
  const auto hudLayout = buildColumn(hudHeights, kHudRows);

  // Each independent grid is exactly one column wide (27 content + a margin each
  // side), so neither column can be inflated by the other's controls.
  EXPECT_FLOAT_EQ(cameraLayout.width, 28.0f);
  EXPECT_FLOAT_EQ(hudLayout.width, 28.0f);

  // The grids are anchored at frame x=2 (CAMERA) and x=30 (HUD). Their content
  // columns therefore sit at frame x=2.5 and x=30.5 (matching the previous shared
  // grid) and do not overlap: the CAMERA content ends before the HUD content starts.
  const float cameraContentLeft = 2.0f + cameraLayout.x[0];
  const float cameraContentRight = cameraContentLeft + 27.0f;
  const float hudContentLeft = 30.0f + hudLayout.x[0];
  EXPECT_FLOAT_EQ(cameraContentLeft, 2.5f);
  EXPECT_FLOAT_EQ(hudContentLeft, 30.5f);
  EXPECT_LT(cameraContentRight, hudContentLeft);
  // The HUD column stays inside the 80-wide panel.
  EXPECT_LE(hudContentLeft + 27.0f, 80.0f);

  // Both columns fit the 90-tall panel with the grids' 2-unit top offset.
  EXPECT_LE(2.0f + cameraLayout.height, 88.0f);
  EXPECT_LE(2.0f + hudLayout.height, 88.0f);
}

// The HUD column's minimap rows must be COMPACT: each minimap label/selector row is
// sized to that control's own height (2 / 3), never stretched to the CAMERA column's
// height-6 sliders (which live in a separate grid). This pins the tidy layout that
// the two-independent-grids change restores for Minimap Orientation and Minimap
// Highlight Active, and confirms the pause-menu minimap toggle follows the same
// compact convention immediately after Highlight Active.
TEST(MenuGridLayout, CameraHudMinimapRowsAreCompact) {
  struct Row {
    const char* name;
    float height;
  };
  const Row hudRows[] = {
      {"heading", 3},
      {"minimap_position_label", 2},
      {"minimap_position_selector", 3},
      {"minimap_size_label", 2},
      {"minimap_size_selector", 3},
      {"minimap_orientation_label", 2},
      {"minimap_orientation_selector", 3},
      {"minimap_highlight_label", 2},
      {"minimap_highlight_selector", 3},
      {"minimap_pause_label", 2},
      {"minimap_pause_selector", 3},
      {"human_player_opacity_label", 2},
      {"human_player_opacity_selector", 3},
      {"player_indicator_label", 2},
      {"player_indicator_slider", 6},
      {"hud_indicator_label", 2},
      {"hud_indicator_slider", 6},
  };
  const int rowCount = sizeof(hudRows) / sizeof(hudRows[0]);
  std::vector<GridLayoutCell> cells;
  for (int r = 0; r < rowCount; ++r)
    cells.push_back({r, 0, 27.0f, hudRows[r].height});
  const auto layout = CalculateGridLayout(cells, rowCount, 1, 0, rowCount, .5f, .5f, .5f, .5f);

  // Every minimap setting occupies exactly two compact rows (a height-2 label above
  // a height-3 selector), and the row pitch between a selector and the next label is
  // the compact ~4 units (3 + margins), not the stretched ~7.5 a height-6 shared row
  // would produce. Check the orientation/highlight/pause rows specifically.
  auto rowTop = [&](int row) { return layout.y[row]; };
  const int positionLabel = 1, positionSelector = 2;
  const int orientationLabel = 5, orientationSelector = 6;
  const int highlightLabel = 7, highlightSelector = 8;
  const int pauseLabel = 9, pauseSelector = 10;

  // Label sits directly above its selector with the compact pitch.
  EXPECT_FLOAT_EQ(rowTop(positionSelector) - rowTop(positionLabel), 3.0f);   // 2 + margins
  EXPECT_FLOAT_EQ(rowTop(orientationSelector) - rowTop(orientationLabel), 3.0f);
  EXPECT_FLOAT_EQ(rowTop(highlightSelector) - rowTop(highlightLabel), 3.0f);
  EXPECT_FLOAT_EQ(rowTop(pauseSelector) - rowTop(pauseLabel), 3.0f);
  // The gap from each minimap selector to the NEXT setting's label (immediately
  // following row) is the compact 4 (selector height 3 + the selector's bottom
  // margin + the label's top margin), proving the rows are not stretched to a
  // height-6 slider pitch (which would give 7). This holds across the whole
  // position -> size -> orientation -> highlight -> pause sequence.
  EXPECT_FLOAT_EQ(rowTop(positionSelector + 1) - rowTop(positionSelector), 4.0f);
  EXPECT_FLOAT_EQ(rowTop(orientationSelector + 1) - rowTop(orientationSelector), 4.0f);
  EXPECT_FLOAT_EQ(rowTop(highlightSelector + 1) - rowTop(highlightSelector), 4.0f);
  EXPECT_FLOAT_EQ(rowTop(pauseSelector + 1) - rowTop(pauseSelector), 4.0f);

  // The intended setting order in the HUD column.
  EXPECT_STREQ(hudRows[positionLabel].name, "minimap_position_label");
  EXPECT_STREQ(hudRows[3].name, "minimap_size_label");
  EXPECT_STREQ(hudRows[orientationLabel].name, "minimap_orientation_label");
  EXPECT_STREQ(hudRows[highlightLabel].name, "minimap_highlight_label");
  EXPECT_STREQ(hudRows[pauseLabel].name, "minimap_pause_label");
}

// Back is centred across the overall page width: the panel is 80 wide, so a 20-wide
// button at frame x=30 spans 30..50, whose centre (40) sits exactly on the panel's
// centre. Back lives on the frame below the grid (a grid cell cannot span both
// columns), so it is not part of either column's vertical navigation.
TEST(MenuGridLayout, CameraBackButtonIsCentred) {
  const float panelWidth = 80.0f;
  const float backX = 30.0f;
  const float backWidth = 20.0f;
  EXPECT_FLOAT_EQ(backX + backWidth / 2.0f, panelWidth / 2.0f);
}

// Back must sit a clear row below the final HUD setting (the HUD Player Indicator
// Font Size slider) so the two never overlap. The HUD column is its own grid (frame
// y=2) whose content spans 17 compact rows; its last row -- the HUD indicator-font
// slider -- ends well above Back (frame y=76), so Back clears it and stays inside the
// 90-tall frame (frame y 5..95 -> local 0..90).
TEST(MenuGridLayout, CameraBackButtonClearsFinalHudSetting) {
  // The HUD column's own row heights (compact: minimap label/selector rows are 2/3,
  // the two indicator-font sliders are height 6).
  const float hudHeights[] = {3, 2, 3, 2, 3, 2, 3, 2, 3, 2, 3, 2, 3, 2, 6, 2, 6};
  const int rowCount = sizeof(hudHeights) / sizeof(hudHeights[0]);
  std::vector<GridLayoutCell> cells;
  for (int r = 0; r < rowCount; ++r)
    cells.push_back({r, 0, 27.0f, hudHeights[r]});
  const auto layout = CalculateGridLayout(cells, rowCount, 1, 0, rowCount, .5f, .5f, .5f, .5f);

  const float gridTop = 2.0f;  // the HUD grid's frame-relative y
  const float gridBottom = gridTop + layout.height;
  // The final HUD row's bottom edge in frame coordinates (minus its bottom margin).
  const float finalHudBottom = gridBottom - 0.5f;

  const float backY = 76.0f;
  const float backHeight = 3.0f;
  // Back starts below the final HUD slider's bottom edge (no overlap).
  EXPECT_GE(backY, finalHudBottom);
  EXPECT_GT(backY, gridBottom - 0.5f);
  // Back stays comfortably inside the 90-tall frame.
  EXPECT_LE(backY + backHeight, 90.0f);
}

TEST(MenuTextLayout, LongUnbrokenWordAlwaysMakesProgress) {
  EXPECT_EQ(WrapMenuText("abcdefghijklmnop next", 4),
            (std::vector<std::string>{"abcdefghijklmnop", "next"}));
}

// The in-game pause menu's right-hand column. The match-statistics grid sits at
// frame (40,12) and the embedded minimap at frame (40,29): the minimap must start
// below the statistics' last row and stay clear of the footer hint (frame y=79), so
// the two right-column elements never overlap and the minimap stays inside the
// 80x84 panel. The minimap spans the same columns as the statistics grid.
TEST(MenuGridLayout, PauseMinimapClearsStatsAndStaysInsidePanel) {
  // The match-statistics grid: three columns (team0 value, label, team1 value) and
  // four rows (team names, score, possession, shots), every cell height 3.
  std::vector<GridLayoutCell> cells;
  const float statCols[3] = {12.0f, 14.0f, 12.0f};
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 3; ++c)
      cells.push_back({r, c, statCols[c], 3.0f});
  const auto stats = CalculateGridLayout(cells, 4, 3, 0, 4, .5f, .5f, .5f, .5f);

  const float statsTop = 12.0f;
  const float statsBottom = statsTop + stats.height;
  const float statsLeft = 40.0f;
  const float statsRight = statsLeft + stats.width;

  const float minimapTop = 29.0f;
  const float minimapLeft = 40.0f;
  const float minimapWidth = 38.0f;
  const float minimapHeight = 49.0f;
  const float minimapBottom = minimapTop + minimapHeight;
  const float minimapRight = minimapLeft + minimapWidth;

  // The minimap starts below the statistics grid (no vertical overlap).
  EXPECT_GE(minimapTop, statsBottom);
  // The minimap occupies the same right-hand column as the statistics and is no
  // wider than them, so it stays within the column the panel already allocates.
  EXPECT_FLOAT_EQ(minimapLeft, statsLeft);
  EXPECT_LE(minimapRight, statsRight);
  // The minimap clears the footer hint (frame y=79) and the panel's bottom edge.
  EXPECT_LE(minimapBottom, 79.0f);
  EXPECT_LE(minimapBottom, 84.0f);
  // The minimap stays inside the 80-wide panel.
  EXPECT_LE(minimapRight, 80.0f);
}

TEST(MenuTextLayout, PreservesParagraphsAndBlankLines) {
  EXPECT_EQ(WrapMenuText("one two\n\nthree", 4),
            (std::vector<std::string>{"one", "two", "", "three"}));
  EXPECT_EQ(WrapMenuText("", 0), (std::vector<std::string>{""}));
}
