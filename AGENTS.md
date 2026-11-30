# Home Soda Machine

The [README](README.md) maps the machine, the product plans and the market.
Read the `AGENTS.md` files along the directory path to your work. Follow the
guide for the task wherever it comes up, including in chat.

- [Parts, sourcing, drawings and print trials](hardware/AGENTS.md)
- [Firmware, bench flashing and display verification](firmware/AGENTS.md)
- [iOS app checks, builds and device installs](ios/AGENTS.md)
- [Builds, scratch files and chat visuals](tools/AGENTS.md)
- [Writing or editing code and documentation](calibration/editing.md)

Keep instructions at the narrowest scope that needs them. Link to the procedure
or evidence that holds the details.

## What Counts

What Derek sees on the website, on the machine's displays and iPhone app, and what
he prints are the measure of the work.
The machine is the same when the site shows the same things and the same solids
print within the kernel's rule. Keep fabrication order files generatable on demand.
An output, check, report or costly site detail that serves none of these can go.

## Speed

Minimize the time from Derek's request to the first relevant source-authored change
visible on the site. Publish completed parts while other parts and focused review
continue. Tell Derek what he can see, what you looked at or ran, and what is ready to print.

## What Runs Every Time

Add work to every edit, commit or build only when Derek asks for that specific thing.
Run a check when someone asks the question it answers. In your own loop, check
what the change touched once. The cost of a recurring check is enough reason to remove it.

## Shared checkout

Use `/Users/derekbredensteiner/Developer/homesodamachine` on `main` for all work
on this Mac. Keep it current with `origin/main`. Never leave your changes
uncommitted because another session edited the same file. Stage new files, commit
your session's paths with `git commit -- <paths>`, and push directly to `main`
without asking for confirmation. When another session has uncommitted edits in a
file you also changed, either commit only your hunks with
[`hsm-land --commit-snapshot`](tools/hsm/git-tools/README.md) (leaving their
working-tree edits intact on disk) or integrate and commit both changes if theirs
are ready — never defer the commit or hand coordination back to Derek. Follow the
[commit message and setting provenance rules](tools/hsm/git-tools/README.md#commit-messages).
Never amend, rebase, or rewrite a commit after it is pushed or its SHA is stamped
into a physical artifact (PCB fab set/silkscreen, firmware publish, or placed
order) — make a follow-up commit instead.
Use [`tools/run`](tools/hsm/run-slots/README.md) for Cargo, slicing and rendering.

## Working with Derek

Look in the repo before asking Derek for information. Use only this Mac when
you need his Chrome.

State what you actually checked, and what you did not. Never call work
"verified", "clean", or "passing" from a partial run, compile/unit test, or
truncated tool output — read full check output before calling it clean. Name
the specific behaviors exercised on hardware, in the browser, or in close-up
renders, and list any changed behaviors that were not exercised live.
