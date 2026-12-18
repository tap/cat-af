# cat-af

Adaptive cancellation for audio, built on [catenae](https://github.com/tap/catenae): a
canceller that learns the paths from a loudspeaker to its microphones and takes the echo away,
the residual suppressor behind it on a call, and the loop that closes a loudspeaker's feedback
around a canceller with the guard that holds it from howling. Its namespace is `cat_af::`.

**Status: the seed.** Its stages were written in catenae, on the branch `AEC`, from MuTap's
echo and feedback cancellers; they move here once, from `AEC` at `4a3c42d`, and are this
library's own from then. [`PLAN.md`](PLAN.md) will say what is decided here.

cat-af builds against a checkout of catenae at a pinned commit, and is a library like any other
written on it: it meets catenae's public contracts and uses nothing private to it.

## License

The license has not been chosen yet. [`NOTICE.md`](NOTICE.md) records what is carried in and the
commit it came from.
