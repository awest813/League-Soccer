#ifndef _HPP_GUI2_VIEW_PLAYERHUD
#define _HPP_GUI2_VIEW_PLAYERHUD

#include "utils/gui2/view.hpp"
#include "utils/gui2/widgets/caption.hpp"
#include "utils/gui2/widgets/image.hpp"

using namespace blunted;

class Match;

class Gui2PlayerHUD : public Gui2View {
public:
  Gui2PlayerHUD(Gui2WindowManager* windowManager, Match* match);
  virtual ~Gui2PlayerHUD();

  virtual void Put();

  // Re-reads the indicator font scale from the configuration and resizes the
  // player-name captions. Called on construction and whenever the scale changes.
  void ReloadIndicatorScale();

protected:
  // Resolves the stored HUD player-indicator percentage (new key, falling back
  // to the legacy key; 100% when neither is present).
  float ReadHudIndicatorPercent() const;

  Match* match;

  Gui2Image* hudBackingImage[2];
  Gui2Caption* playerNameCaption[2];
  Gui2Caption* roleCaption[2];
  Gui2Caption* conditionCaption[2];
  Gui2Image* staminaImage[2];
  Gui2Image* powerGaugeImage[2];

  float indicatorScale;

  std::string lastPlayerName[2];
  std::string lastRole[2];
  std::string lastCondition[2];
  float lastStamina[2];
  float lastPowerGauge[2];
};

#endif
