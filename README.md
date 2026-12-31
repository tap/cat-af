# cat-af

Adaptive cancellation for audio, built on [catenae](https://github.com/tap/catenae): a
canceller that learns the paths from a loudspeaker to its microphones and takes the echo away,
the residual suppressor behind it on a call, and the loop that closes a loudspeaker's feedback
around a canceller with the guard that holds it from howling. Its namespace is `cat_af::`.

**Status:** the cancellers are here with their batteries, their C ABI, two notebooks and a
guide. Its stages were written in catenae, on the branch `AEC`, from MuTap's echo and feedback
cancellers; they moved here once, from `AEC` at `4a3c42d`, and are this library's own from then.
[`PLAN.md`](PLAN.md) says what is decided here.

cat-af builds against a checkout of catenae at a pinned commit, and is one of its *companion
libraries*. Like any library built on catenae, it meets catenae's public contracts and uses
nothing private to it.

```sh
scripts/fetch_catenae.sh                         # catenae at the pin, into ../catenae
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

## License

The license has not been chosen yet. [`NOTICE.md`](NOTICE.md) records what is carried in and the
commit it came from.
