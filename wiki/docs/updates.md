# Updates

[Wiki](README.md)

The installed service keeps Screenshot Toolkit up to date from this repository's releases, including the development builds of `main`. There is nothing to click and no administrator prompt.

- It checks each time the program starts and every 12 hours after that, and retries an hour after a failed check. **Check for Updates** in the About window checks immediately and installs whatever it finds.
- A build counts as newer only if its build number, the number of commits on `main` behind it, is higher. A build made from a commit that isn't on GitHub is never replaced.
- Downloads run in the background at low priority, through the proxy set in your Windows settings. A file is only used once its size and SHA-256 match the release.
- The update is installed when no thumbnail, drag, or scrolling capture is on screen and the keyboard and mouse have been idle for a minute. The new version starts before the old one exits, so screenshots are unavailable for at most a few tens of milliseconds.

Set `AutoUpdate=0` in [settings.ini](settings.md) to turn off the automatic checks. **Check for Updates** still works.

How the service downloads and swaps the file is described in [The service, installing, and updating](service-and-updates.md).
