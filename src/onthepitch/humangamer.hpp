#ifndef _HPP_HUMANGAMER
#define _HPP_HUMANGAMER

#include "../hid/ihidevice.hpp"
#include "defines.hpp"
#include "player/controller/humancontroller.hpp"
#include "scene/scene3d/scene3d.hpp"

using namespace blunted;

class Team;

enum e_PlayerColor {
  e_PlayerColor_Blue,
  e_PlayerColor_Green,
  e_PlayerColor_Red,
  e_PlayerColor_Yellow,
  e_PlayerColor_Purple,
  e_PlayerColor_Default
};

class HumanGamer {
public:
  HumanGamer(Team* team, IHIDevice* hid, e_PlayerColor color);
  virtual ~HumanGamer();

  int GetSelectedPlayerID() const;
  Player* GetSelectedPlayer() const { return selectedPlayer; }
  void SetSelectedPlayerID(int id);
  // Keeps this gamer on one player (a Player-mode career's footballer): while
  // that player is on the pitch, every selection resolves to them. -1 unlocks.
  void SetLockedPlayerID(int id) { lockedPlayerID = id; }
  int GetLockedPlayerID() const { return lockedPlayerID; }
  IHIDevice* GetHIDevice() { return hid; }
  HumanController* GetHumanController() { return controller; }

  // Raw device direction mapped through the active gameplay camera, so player
  // switching follows screen-relative input in non-Broadcast perspectives.
  Vector3 GetCameraRelativeDirection() const;

  e_PlayerColor GetPlayerColor() const { return playerColor; }

  void PreparePutBuffers();
  void Put();

protected:
  Team* team;
  IHIDevice* hid;
  HumanController* controller;

  e_PlayerColor playerColor;
  Player* selectedPlayer;
  int lockedPlayerID = -1;
};

#endif
