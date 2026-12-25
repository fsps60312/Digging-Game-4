# Developer Website

The standalone developer website lives here and is intentionally separate from `web/`, which builds the browser game preview mirrored from the C++ engine.

- `index.html`, `app.js`, and `site.css` are the site source.
- `docs/developer/ideas/*.md` is the source of truth for backlog entries.
- `build.js` validates those entries and generates `ideas.json`.
- `test_verify.js` checks the generated data and website structure.

From the repository root, run:

```sh
node www/build.js
node www/test_verify.js
python3 -m http.server 8000
```

Then open `http://localhost:8000/www/`. The same directory can be published as a static site under GitHub Pages.
