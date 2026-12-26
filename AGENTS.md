# Home Soda Machine

The [README](README.md) maps the machine, the product plans and the market.
Read the `AGENTS.md` files along the directory path to your work. Follow the
guide for the task wherever it comes up, including in chat.

- [Parts, sourcing, drawings and print trials](hardware/AGENTS.md)
- [Firmware, bench flashing and display verification](firmware/AGENTS.md)
- [iOS app checks, builds and device installs](ios/AGENTS.md)
- [Builds, scratch files and chat visuals](tools/AGENTS.md)
- [Writing or editing code and documentation](calibration/editing.md)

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
Publish what there is now, broken included: “I WANT TO SEE THINGS BROKEN.” When something is
missing or wrong, the build goes on without it and the site says so. A check for what is missing
is something he looks at on the site, never a step of the build: “I don't want *anything* added
to my build time please”.

## Shared checkout

Use `/Users/derekbredensteiner/Developer/homesodamachine` on `main` for all work
on this Mac. When a file you changed also holds another session's uncommitted edits,
commit the file as it stands: who commits an edit does not matter, only that it gets
committed. The post-commit hook lands each commit through
[`hsm-land`](tools/hsm/git-tools/README.md) and leaves other sessions' working files in place.
Use [`tools/run`](tools/hsm/run-slots/README.md) for Cargo, slicing and rendering.

## Working with Derek

For CAD geometry renders, published model links, and machine visuals, follow
[`.agents/skills/visualize/SKILL.md`](.agents/skills/visualize/SKILL.md).

When a response links to the part(s) in question on `homesodamachine.com` (3D model, Print view,
material page, or pick link), set those website links off in a visually distinct block (such as a
standalone blockquote at the top of the reply, separated from prose and local file links) so Derek
can spot them immediately while scanning.

When Derek asks to see something about a part (a fit, a clearance, a choice we made), show it on
the part: a view of the 3D model with “the visual and the numbers and basic labels” drawn there,
not a pane or a table of text beside it.

A direction word of Derek's (“vertical alignment”, “inside”, “that other side”) can run along
either axis or face either way. Before you move the thing, try both against the rest of his
message (which way is he already moving it, and what does his next sentence need there?), take
the one that fits, and say in the first reply which two things it now sits between.
