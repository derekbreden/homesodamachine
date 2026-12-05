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
continue. Tell Derek what he can see and what is ready to print.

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

Derek is a visual learner: prefer showing a visual whenever a picture, diagram,
render, screenshot, or interactive view communicates the result better than prose
alone (see [`.claude/skills/visualize/SKILL.md`](.claude/skills/visualize/SKILL.md)).
Whenever a session captures or generates images to inspect or verify work (app or
browser screenshots, `panelcam` display photos, CAD renders, drawing renders,
camera frames, or illustrations), share the relevant ones in the reply rather than
only listing or summarizing them in prose — ideally as inline thumbnails when the
host supports inline embeds or images, and at minimum as a clickable gallery
artifact or direct clickable `file://` image links.

When a response links to the part(s) in question on `homesodamachine.com` (3D model, Print view,
material page, or pick link), set those website links off in a visually distinct block (such as a
standalone blockquote at the top of the reply, separated from prose and local file links) so Derek
can spot them immediately while scanning.
