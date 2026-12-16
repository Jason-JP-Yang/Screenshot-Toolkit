# Settings, privacy, and permissions

[Wiki](README.md)

## settings.ini

Most people never need to change anything. If you do, the settings for everyone on the PC are in `%ProgramData%\Screenshot Toolkit\settings.ini`. Editing the file requires administrator rights, and changes take effect after **Quit** and **Quick Restart** in the About window.

| Key | Default | Meaning |
|---|---|---|
| `GalleryFolder` | *(empty)* | Where screenshots are saved. Empty means `Pictures\Screenshots`. Variables such as `%USERPROFILE%` work |
| `DwellSeconds` | `3` | How many seconds a thumbnail stays on screen |
| `CaptureIncludesThumbnails` | `0` | Set to `1` to let screenshots include the program's own thumbnails |
| `DeleteToRecycleBin` | `1` | Set to `0` to delete screenshots dropped on the rubbish bin permanently |
| `AutoUpdate` | `1` | Set to `0` to turn off the automatic update checks |

Everything else is set when the program is built. See [Defaults in code](configuration.md).

## Privacy

Screenshots never leave your PC. The only network traffic is checking this repository's releases for updates and downloading them, and `AutoUpdate=0` turns off the automatic part.

## Permissions

The program runs under your own account without administrator rights, so drag and drop, the clipboard, and opening files work just as they do for any other app.

To be useful everywhere, a screenshot tool has to see its keys even while an administrator window has focus, and its thumbnails have to stay visible over Start and Task View. Windows allows that only for programs with the **UI Access** right, such as Magnifier and the on-screen keyboard. That right can only be granted by SYSTEM, which is why a small service starts the program. It is also why the program is installed in Program Files: the service starts it without asking, so it must be a file only administrators can replace.

The keys are only intercepted while the program is running. When it isn't, Windows behaves as usual.
