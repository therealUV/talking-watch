# Contributing to Ticko

Thanks for wanting to help! A few simple rules keep the project safe for kids and parents.

## How to contribute

1. **Fork** the repo and create a branch for your change.
2. Open a **pull request** into `main`. Direct pushes to `main` are blocked.
3. Every pull request needs the maintainer's approval before it can be merged.
   Nothing is merged automatically.

Small, focused pull requests with a clear description are the easiest to review.
For bigger changes, please open an issue first so we can agree on the idea.

## Ground rules

- **Original art and audio only.** No Disney or other copyrighted characters,
  images, music or voices.
- **No secrets.** Never commit API keys, Wi-Fi passwords, flash backups or `.env` files.
- **Works offline.** The watch must work fully offline after setup (except time sync).
  Do not add cloud services, paid services or new hardware without discussing it first.
- **Cite pin numbers.** Any GPIO or register you use must point to the Waveshare
  schematic or example it came from.
- **Hebrew text** changes need a native-speaker check; say so in the PR.

## Testing

- `make -C watch-firmware/tests` must pass.
- Say in the PR whether you tested on a real watch (which board, which edition)
  or only built it.

By opening a pull request you agree your contribution is released under the
project's [MIT License](LICENSE) and covered by the [disclaimer](DISCLAIMER.md).
