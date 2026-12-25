# Ideas Backlog

Add one Markdown file per future idea in this directory. Start from the format below; the build validates metadata, related file paths, unique IDs, and required review information for deferred ideas.

```md
---
id: short-kebab-case-id
title: Short descriptive title
status: inbox
area: Rendering
size: unknown
time_sensitivity: ongoing
review_by:
why_deferred:
issue:
files:
  - src/path/to/relevant_file.cpp
---

Describe the motivation and the next useful step.
```

Allowed statuses: `inbox`, `accepted`, `deferred`, `closed`. Allowed sizes: `unknown`, `small`, `medium`, `large`. Timing is either `ongoing` or `time-sensitive`. Deferred ideas must include a reason and an ISO date (`YYYY-MM-DD`) in `review_by`. GitHub issue links are optional and should use an issue URL.

Accepted ideas can be linked to a GitHub issue when they are ready to schedule. Keep the entry as a short rationale and context record rather than duplicating the issue's task checklist.
