#ifndef _HPP_GUI2_WINDOWMANAGER
#define _HPP_GUI2_WINDOWMANAGER

#include <functional>
#include <vector>

#include "defines.hpp"
#include "page.hpp"
#include "scene/objects/image2d.hpp"
#include "scene/scene2d/scene2d.hpp"
#include "style.hpp"
#include "view.hpp"
#include "widgets/root.hpp"

namespace blunted {

class Gui2WindowManager {
public:
  Gui2WindowManager(std::shared_ptr<Scene2D> scene2D, float aspectRatio, float margin);
  virtual ~Gui2WindowManager();

  void Exit();

  Gui2Root* GetRoot() { return root; }
  Gui2View* GetFocus();
  void SetFocus(Gui2View* view);

  void Process();

  void GetCoordinates(float x_percent, float y_percent, float width_percent, float height_percent,
                      int& x, int& y, int& width, int& height) const;
  int GetWidthPixels(float percentage);
  int GetHeightPixels(float percentage);
  float GetWidthPercent(int pixels);
  float GetHeightPercent(int pixels);
  // The effective (letterbox-corrected) canvas size in pixels. Because margin is 0
  // these equal the real window size, and they are the exact dimensions that
  // GetCoordinates scales percent coordinates against, so geometry computed from
  // them round-trips through SetPosition/SetSize without drift.
  int GetWindowWidthPixels() const { return int(effectiveW); }
  int GetWindowHeightPixels() const { return int(effectiveH); }
  float GetWidthPercentForHeight(float height_percent, float contentAspectRatio) const {
    assert(contentAspectRatio > 0.0f);
    return height_percent * contentAspectRatio / aspectRatio;
  }
  float GetHeightPercentForWidth(float width_percent, float contentAspectRatio) const {
    assert(contentAspectRatio > 0.0f);
    return width_percent * aspectRatio / contentAspectRatio;
  }

  boost::intrusive_ptr<Image2D> CreateImage2D(const std::string& name, int width, int height,
                                              bool sceneRegister = false);
  void UpdateImagePosition(Gui2View* view) const;
  void RemoveImage(boost::intrusive_ptr<Image2D> image) const;

  // A view's on-screen rectangle in canvas pixels, resolved from its derived
  // (parent-summed) percent position and size. Use this to allocate a pixel area
  // for content that is positioned inside a nested container.
  void GetViewRect(const Gui2View* view, int& x, int& y, int& w, int& h) const;

  void BlackoutBackground(bool onOff);

  void MarkForDeletion(Gui2View* view);

  void SetTimeStep_ms(unsigned long timeStep_ms) { this->timeStep_ms = timeStep_ms; };
  unsigned long GetTimeStep_ms() { return timeStep_ms; };

  bool IsFocussed(Gui2View* view) {
    if (focus == view)
      return true;
    else
      return false;
  }

  Gui2Style* GetStyle() { return style; }

  void Show(Gui2View* view);
  void Hide(Gui2View* view);

  float GetAspectRatio() const { return aspectRatio; }

  void SetPageFactory(Gui2PageFactory* factory) {
    pageFactory = factory;
    factory->SetWindowManager(this);
  }
  Gui2PageFactory* GetPageFactory() { return pageFactory; }
  Gui2PagePath* GetPagePath() { return pagePath; }

  std::function<void()> onSoundClick;
  std::function<void()> onSoundHover;

  void PlayClickSound() {
    if (onSoundClick)
      onSoundClick();
  }
  void PlayHoverSound() {
    if (onSoundHover)
      onSoundHover();
  }

protected:
  std::shared_ptr<Scene2D> scene2D;
  float aspectRatio;
  float margin;
  float effectiveW;
  float effectiveH;

  boost::intrusive_ptr<Image2D> blackoutBackground;

  Gui2Root* root;
  Gui2View* focus;

  std::vector<Gui2View*> pendingDelete;

  unsigned long timeStep_ms;

  Gui2Style* style;

  Gui2PageFactory* pageFactory;
  Gui2PagePath* pagePath;
};

}  // namespace blunted

#endif
