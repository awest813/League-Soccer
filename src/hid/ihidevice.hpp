#ifndef _HPP_HIDEVICE
#define _HPP_HIDEVICE

#include <mutex>
#include <string>

#include "base/math/vector3.hpp"

using namespace blunted;

enum e_HIDeviceType { e_HIDeviceType_Keyboard, e_HIDeviceType_Gamepad, e_HIDeviceType_Scripted };

enum e_ButtonFunction {
  e_ButtonFunction_Up,
  e_ButtonFunction_Right,
  e_ButtonFunction_Down,
  e_ButtonFunction_Left,
  e_ButtonFunction_LongPass,
  e_ButtonFunction_HighPass,
  e_ButtonFunction_ShortPass,
  e_ButtonFunction_Shot,
  e_ButtonFunction_KeeperRush,
  e_ButtonFunction_Sliding,
  e_ButtonFunction_Pressure,
  e_ButtonFunction_TeamPressure,
  e_ButtonFunction_Switch,
  e_ButtonFunction_Special,
  e_ButtonFunction_Sprint,
  e_ButtonFunction_Dribble,
  e_ButtonFunction_Select,
  e_ButtonFunction_Start,
  e_ButtonFunction_Size
};

enum e_ControllerButton {
  e_ControllerButton_Up,
  e_ControllerButton_Right,
  e_ControllerButton_Down,
  e_ControllerButton_Left,
  e_ControllerButton_Y,
  e_ControllerButton_B,
  e_ControllerButton_A,
  e_ControllerButton_X,
  e_ControllerButton_L1,
  e_ControllerButton_L2,
  e_ControllerButton_R1,
  e_ControllerButton_R2,
  e_ControllerButton_Select,
  e_ControllerButton_Start,
  e_ControllerButton_Size
};

class IHIDevice {
public:
  virtual ~IHIDevice() {}

  virtual void LoadConfig() = 0;
  virtual void SaveConfig() = 0;

  virtual void Process() = 0;

  virtual bool GetButton(e_ButtonFunction buttonFunction) = 0;
  virtual float GetButtonValue(e_ButtonFunction buttonFunction) = 0;  // for analog support
  virtual void SetButton(e_ButtonFunction buttonFunction, bool state) = 0;
  virtual bool GetPreviousButtonState(e_ButtonFunction buttonFunction) = 0;
  virtual Vector3 GetDirection() = 0;

  // Secondary (right) analog stick as a device-space direction: x = right,
  // y = up, already radial-deadzone filtered and magnitude-capped at 1.
  // Devices without a right stick (keyboard) return the zero vector.
  virtual Vector3 GetRightStick() { return Vector3(0); }

  virtual void SetRumble(float low_frequency, float high_frequency, unsigned int duration_ms) = 0;

  e_HIDeviceType GetDeviceType() const { return deviceType; }
  // Stable key for saved settings; not meant for display.
  std::string GetIdentifier() const { return identifier; }
  // Human-readable device name for menus.
  std::string GetDisplayName() const { return displayName.empty() ? identifier : displayName; }

  // True for the autonomous test controller (ScriptedGamepad) used by the
  // headless "gamepad controls" smoke match. Real keyboards/gamepads are false.
  virtual bool IsScriptedInput() const { return false; }

protected:
  e_HIDeviceType deviceType;
  std::string identifier;
  std::string displayName;

  std::mutex mutex;
};

#endif
