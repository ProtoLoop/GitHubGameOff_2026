# Architecture

These documents explain how the project is put together and why. They give us
a shared reference for design work and help keep similar systems consistent.

Each file has a different job:

| Document | What it contains |
| --- | --- |
| [Principles](principles.md) | The main ideas we keep in mind while developing |
| [Patterns](patterns.md) | Approaches we use repeatedly to solve the same kind of problem |
| [Conventions](conventions.md) | How project code is expected to be written |
| [Decisions](decisions.md) | Important choices and the reasons behind them |
| [Architecture Backlog](backlog.md) | Architectural questions that still need a decision |
| [Development guide](../development.md) | Build structure, dependencies, runtime boundaries, and configure/build/run instructions |

Mosaic system references:

| Document | What it contains |
| --- | --- |
| [File formats](../../Mosaic/docs/FILE_FORMATS.md) | Saved level JSON and validation |
| [Rendering](../../Mosaic/docs/RENDERING.md) | Versioned sampling, masks, and transforms |
| [Editor behavior](../../Mosaic/docs/EDITOR_BEHAVIOR.md) | Tools, selection, resizing, and history |
| [Project I/O](../../Mosaic/docs/PROJECT_IO.md) | Discovery, level selection, HTTP, and saves |

The categories are related but should stay separate. Principles guide our
judgment. Patterns show how we put those principles into practice. Conventions
record concrete expectations for project code. Decisions record why we chose
one direction over another. System descriptions explain how the parts fit
together and distinguish current behavior from planned work.

Deployment is covered by the decisions on
[GitHub Pages and sibling worktrees](decisions.md#github-pages-deployment-and-sibling-worktrees)
and [browser cache invalidation](decisions.md#browser-cache-invalidation).
See the development guide for [worktree setup](../development.md#source-and-deployment-worktrees)
and [staging and publication](../development.md#stage-a-github-pages-deployment).

## Writing style

Write these documents for developers working in the code:

- Use direct, conversational language.
- Prefer familiar words and short sentences.
- Say what the project does or expects instead of using abstract architecture
  language.
- Keep technical terms when they add precision, and explain uncommon ones.
- Ground guidance in real project choices rather than generic software advice.
- State tradeoffs plainly.
- Keep principles short enough to remember. Put detailed rules and examples in
  patterns, decisions, or the system description.
- Remove wording that sounds authoritative but does not help someone make a
  decision.

## Keeping these documents useful

- Document choices that are intentional and likely to matter again. Do not
  catalog every implementation detail.
- Update a pattern when its rules or intended use change.
- Keep conventions concrete and consistent with the codebase.
- Do not rewrite the history in an accepted decision. Add a new decision and
  mark the old one as superseded.
- Link to representative code instead of copying large sections that will
  quickly become stale.
