# Make a release

Once the changes pass CI, push a version tag such as `v0.1.1`. The release workflow builds and checks the compiler on Linux, Windows, and macOS. If all the jobs pass, it creates a GitHub Release with generated notes and a zip for each platform. Each zip includes `yukic` and the C runtime file it needs to build programs.

After unzipping, run `yukic` from that folder so it can find `src/net/net.c`.

If a build or test fails, the release won't go out. Fix the issue, move the tag to the corrected commit, then push the tag again.
