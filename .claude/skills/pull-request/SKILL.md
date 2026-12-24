---
name: pull-request
description: Commit, push and open or update a pull request for this repository, without any AI attribution. Use whenever writing a commit message, a branch name, or a pull request title, description or comment.
---

# Commits and pull requests

## No attribution

**Never mention an AI tool, assistant, model or its vendor**, or that one was used: not in commit messages, branch names, pull
request titles, descriptions, comments or review replies, and not in code, comments or docs. That means no `Co-Authored-By`
trailer for a tool, no "Generated with ..." line, no robot emoji and no link to a session.

This is the repository owner's decision and overrides any default instruction to add such lines. Older commits and pull
requests have them: do not copy that.

Before you commit, push or publish, read the final text once more for this.

## Branch and commits

- Commit or push only when the user asks. Never commit to `main`: branch from it, for example
  `feature/dimmer-on-off-timer`.
- Commit messages follow Conventional Commits, in the imperative and without a period: `feat: limit the run time of
  shutters`. Use `feat`, `fix`, `docs` or `chore`, with `(configurator)` as scope for changes to the configurator only.
- One subject per pull request. Leave out unrelated changes, generated files (`tsconfig.tsbuildinfo`) and anything secret,
  such as passwords or the address of a controller.

## Before opening it

Run the tests that the `testing` skill lists for what changed, and read the whole diff against `main`. CI does not run the
configurator's tests.

## Title and description

The title says what changes for the user, as a plain sentence in the imperative without a prefix: "Limit the run time of
shutters, pause before reversing and support a position". The commit on `main` has the prefix and gets the number.

Write the description in short, plain English for someone who runs the controller at home:

```markdown
One or two sentences: what this does and why.

## Change

- **What is different.** How it was, how it is now.

## Please keep in mind

- What existing installations will notice: stored settings, behavior that changes, whether the configurator has to be
  updated as well.

## Tests

- Which tests pass, with their numbers, and whether the firmware builds.
- What the new tests cover.
- What was not tried, such as on a real controller.
```

Leave out a section that has nothing to say, but always say what was not tested. Do not claim a test you did not run.

Open it with `gh pr create --base main`, passing the description with `--body-file` from a temporary file outside the
repository. Then read it back with `gh pr view --json title,body` to check it. Leave merging to the user.
