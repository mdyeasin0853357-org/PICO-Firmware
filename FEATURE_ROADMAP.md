# PICO Feature Roadmap

## UI framework
- Owner Mode: PICO Core, clock/weather, greeting, AI Assistant, Browser, 3D Models, Games.
- Public Mode: PICO Core, YouTube, Google, My Files.
- Settings, Wi-Fi, Power controls.
- Portrait 320x480 glass-style interface.

## Planned modules (not yet implemented)
- Cloud AI client (HTTPS + JSON; API key stored securely)
- Permission manager (confirm before important file changes)
- SD conversation history and offline study notes
- Browser / web view strategy (likely remote/content service; ESP32-S3 cannot run a full desktop browser)
- 360p media playback (codec, RAM and network limits must be tested)
- 2D games; very lightweight 3D/model viewer
- INMP441 I2S microphone and external speaker (verify GPIO and connector before wiring)
- Wi-Fi hotspot / connected-device list; extender is experimental and may have low throughput
- ESP32-C6 companion and LTE expansion are future hardware options
