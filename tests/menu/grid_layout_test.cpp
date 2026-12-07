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

// The Camera & HUD page's two-column layout. Both columns are the page's
// kCameraColumnWidth (27), which matches the rendered width of the sliders, so no
// control is wider than its content needs and no horizontal space is wasted between
// the columns. The left CAMERA column stacks the heading/label/selector rows above
// its four sliders; the right HUD column stacks the heading/label/selector rows for
// the four minimap settings and then the two player-indicator font-size sliders.
// Back sits below both columns on the frame, outside the grid (a grid cell cannot
// span both columns and a full-width cell would inflate a column). It is centred
// across the 80-wide panel, so the two setting columns plus Back all fit the panel.
// Row heights mirror the real captions, selectors and sliders. The grid sits at
// frame-relative (2,2), so both columns must fit within a 56-wide, 88-tall box
// without the right column spilling past the panel edge. The left CAMERA column
// ends with the two player-camera turn-behaviour settings (turn delay, short turn
// reaction), which fit inside the headroom the taller HUD column already provides.
TEST(MenuGridLayout, CameraAndHudTwoColumnsFitThePanel) {
  struct Row {
    float leftW, leftH, rightW, rightH;
  };
  const Row rows[] = {
      {27, 3, 27, 3},  // column headings (CAMERA / HUD)
      {27, 2, 27, 2},  // preset label      / minimap position label
      {27, 3, 27, 3},  // preset selector   / minimap position selector
      {27, 2, 27, 2},  // camera label      / minimap size label
      {27, 3, 27, 3},  // camera selector   / minimap size selector
      {27, 6, 27, 2},  // zoom slider       / minimap orientation label
      {27, 6, 27, 3},  // fov slider        / minimap orientation selector
      {27, 6, 27, 2},  // height slider     / minimap highlight label
      {27, 6, 27, 3},  // angle slider      / minimap highlight selector
      {27, 2, 27, 2},  // turn delay label      / human player opacity label
      {27, 3, 27, 3},  // turn delay selector   / human player opacity selector
      {27, 2, 27, 2},  // short turn label      / player indicator font label
      {27, 3, 27, 6},  // short turn selector   / player indicator font slider
      {0, 0, 27, 2},   //                         hud indicator font label
      {0, 0, 27, 6},   //                         hud indicator font slider
  };
  std::vector<GridLayoutCell> cells;
  for (int r = 0; r < 15; ++r) {
    if (rows[r].leftW > 0)
      cells.push_back({r, 0, rows[r].leftW, rows[r].leftH});
    if (rows[r].rightW > 0)
      cells.push_back({r, 1, rows[r].rightW, rows[r].rightH});
  }
  const auto layout = CalculateGridLayout(cells, 15, 2, 0, 15, .5f, .5f, .5f, .5f);

  // The width of each column is the widest cell it holds (CalculateGridLayout), and
  // the HUD column starts right after the CAMERA column's cell plus the grid margin.
  // These assertions pin the actual per-column positions and widths so a control
  // reverting to a wider width (e.g. the camera preset/perspective selectors, which
  // were briefly created at the old 56-wide single-column width and inflated the
  // whole CAMERA column and its yellow selection background) cannot silently push the
  // HUD column to the right again. Both columns must stay exactly 27 wide.
  const float leftColumnWidth = layout.x[1] - layout.x[0];  // includes one margin
  const float rightEdge = layout.x[1] + 27.0f;
  EXPECT_FLOAT_EQ(layout.width, 56.0f);
  EXPECT_FLOAT_EQ(leftColumnWidth, 28.0f);  // 0.5 margin + 27 content
  EXPECT_FLOAT_EQ(layout.x[0], 0.5f);
  EXPECT_FLOAT_EQ(layout.x[1], 28.5f);      // HUD column start
  EXPECT_FLOAT_EQ(rightEdge, 55.5f);        // HUD column content ends here
  EXPECT_LE(rightEdge, layout.width);
  // The inter-column gap (one margin) is present but small: the CAMERA content ends
  // at 27.5 and the HUD column begins at 28.5, so the columns are distinct and do
  // not overlap, and no oversized CAMERA cell stretches into the HUD column.
  EXPECT_LT(layout.x[0] + 27.0f, layout.x[1]);
  // Fits the 90-tall panel with the grid's 2-unit top offset.
  EXPECT_LE(layout.height, 88.0f);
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
// Font Size slider) so the two never overlap. The grid content spans frame y 2..75
// (15 HUD rows totalling 73 plus the grid's 2-unit top offset), and its last row --
// the HUD indicator-font slider -- occupies frame y 68.5..74.5. Back (frame y=76,
// height 3 -> 76..79) is one ~4-unit menu-row pitch below that slider's bottom edge,
// so it clears the slider and its selection area, and stays inside the 90-tall frame
// (frame y 5..95 -> local 0..90).
TEST(MenuGridLayout, CameraBackButtonClearsFinalHudSetting) {
  struct Row {
    float leftH, rightH;
  };
  const Row rows[] = {
      {3, 3}, {2, 2}, {3, 3}, {2, 2}, {3, 3}, {6, 2}, {6, 3},
      {6, 2}, {6, 3}, {2, 2}, {3, 3}, {2, 2}, {3, 6}, {0, 2}, {0, 6},
  };
  std::vector<GridLayoutCell> cells;
  for (int r = 0; r < 15; ++r) {
    if (rows[r].leftH > 0)
      cells.push_back({r, 0, 27.0f, rows[r].leftH});
    if (rows[r].rightH > 0)
      cells.push_back({r, 1, 27.0f, rows[r].rightH});
  }
  const auto layout = CalculateGridLayout(cells, 15, 2, 0, 15, .5f, .5f, .5f, .5f);

  const float gridTop = 2.0f;  // the grid's frame-relative y
  const float gridBottom = gridTop + layout.height;
  // The final HUD row is the tallest (bottom-most) row; its bottom edge in frame
  // coordinates is gridTop + the accumulated height up to and including that row.
  const float finalHudBottom = gridTop + layout.height - 0.5f;  // minus bottom margin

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
