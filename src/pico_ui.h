#pragma once

namespace PicoUI {

  enum class Mode {
    OWNER,
    PUBLIC
  };

  void begin();
  void update();

  void setMode(Mode mode);
  Mode getMode();

}
