Free-Volt 0.9.4

Extract this ZIP directly into an existing Re-Volt or RVGL installation.
freevolt.exe must be beside the existing cars, levels, gfx, models and wavs folders.
Launch freevolt.exe. Windows and a Vulkan or OpenGL 2.0-capable graphics driver are required.

This package contains the Free-Volt executable, SDL3 and Free-Volt UI assets,
including supplemental frontend menu textures. It contains no complete
cars or tracks, personal settings, saves, replays, screenshots or debug symbols.

At least one complete car and one playable track must already be installed.
Free-Volt creates its own settings/progress in saves/; custom cups use cups/.

---------

LAUNCH PARAMETERS

Add these parameters after freevolt.exe in a command prompt or in the Target
field of a Windows shortcut. Keep quotes around an executable path containing
spaces, and put the parameters outside those quotes.

No parameters
  Start the game normally, using your saved settings.

-window <width> <height>
  Start in windowed mode at the specified size, overriding the saved display
  mode and resolution. Both dimensions must be whole numbers: width from 320
  to 16384, height from 240 to 16384.
  Example: freevolt.exe -window 1280 720

-render <auto|vulkan|opengl>
  Force the renderer for this launch, overriding the saved preference.
  Auto (the default) tries Vulkan first, then OpenGL 2.0 if Vulkan cannot
  initialize. Video Settings also saves
  a renderer preference; changes there take effect after restarting the game.
  Example: freevolt.exe -render opengl

-debug
  Enable debug mode and open the diagnostic console alongside the game.
  Diagnostic logs and crash reports are written to the logs/ folder.
  Example: freevolt.exe -debug

The window and debug options can be combined:
  freevolt.exe -window 1280 720 -debug
  "C:\Games\Re-Volt\freevolt.exe" -window 1280 720

---------

LICENSE - FREE OF CHARGE

Free-Volt is free. Never pay for it. If you paid for Free-Volt, request a refund
from the person or service that charged you.

This project is and always will remain free of charge. Free-Volt is an add-on
built on top of Re-Volt and requires an existing Re-Volt installation.
