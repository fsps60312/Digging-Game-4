# Developer Notes

The standalone developer website lives in [`www/`](../../www/), separate from the game preview under `web/`. It includes an ideas backlog and a source-file code map. Browse the [ideas backlog](ideas/README.md) for contribution details.

Run `node www/build.js` after changing an idea entry to regenerate `www/ideas.json`. Run `node www/test_verify.js` to verify the website and backlog data.
