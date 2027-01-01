
#pragma once

namespace PicoUI {

  enum class Mode {
    OWNER,
    PUBLIC
  };

  enum class Page {
    HOME,
    SETTINGS,
    NETWORK,
    DISPLAY_SETTINGS,
    SOUND,
    STORAGE,
    APPS,
    SECURITY,
    PRIVACY,
    POWER,
    SYSTEM,
    ABOUT,
    AI_ASSISTANT,
    BROWSER,
    WALLPAPER,
    FILE_MANAGER,
    GALLERY,
    VIDEO_PLAYER,
    MUSIC_PLAYER,
    GAMES,
    MODELS,
    STUDY,
    NOTES,
    CALCULATOR,
    CALENDAR,
    CLOCK,
    WEATHER,
    BLUETOOTH,
    PHONE_LINK
  };

  void begin();
  void update();

  void setMode(Mode mode);
  Mode getMode();

  void openPage(Page page);
  Page getCurrentPage();

  void goHome();
  void goBack();

  // Internal page helpers shared by UI event callbacks.
  void applyHomeWallpaper();
  void createWallpaperPage();

}
