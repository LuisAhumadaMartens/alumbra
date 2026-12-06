#ifndef PENUMBRA_DESKTOP_DESKTOP_WINDOW_CONTROL_H_
#define PENUMBRA_DESKTOP_DESKTOP_WINDOW_CONTROL_H_

#include <SDL3/SDL_video.h>

#include <functional>
#include <memory>

namespace penumbra::desktop {

class GpuPresenter;

class DesktopWindowControl {
 public:
  virtual ~DesktopWindowControl() = default;
  virtual bool AttachWindow(
      SDL_Window* window, std::shared_ptr<void> lifetime,
      std::function<void(GpuPresenter*)> on_presenter) = 0;
  virtual void DetachWindow(SDL_Window* window) = 0;
};

}

#endif
