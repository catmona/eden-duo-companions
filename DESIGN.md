# Design: eden-duo-companions
render: python ~/personal/eden-duo-build/acnh-v3/lab/lab.py --all --out .senti/render

## Rules (each answerable yes or no from a render)
- No card reads as a table: no ruled rows of label/value pairs; values sit in game-styled panels with art. source: "I like what's shown on the wardrobe card but again it kinda looks like a spreadsheet. we need it to be designed better" (2026-12-07, 9-replay #10)
- Every image, frame, font and animation comes from the game's own assets (gametex/ index), none drawn or stand-in. source: "again make sure everything is done using REAL game assets and styles and animations and stuff" (2026-12-07, 9-replay #12)

## Open (needs the owner's detail before it can be judged)
- <the line the owner named>: <what it should look like>. source: "i still dont like that line. make it look better" (2026-12-07, 9-replay #11; needs the owner's detail)

## Leave out (unless a Rule above asks for it)
Each is yes/no from a render. The first four are the ones named from felipebasurto/unslop-ui's 24 rules (research/sweep/round-2/looks-and-writing.md:51, audit 5-sweep row 12); the rest were added 12-08 from the same family and are not from that list.
- No eyebrow labels (small caps text above a heading that repeats it).
- No 01 / 02 / 03 numbering on items that have no order.
- No status dots next to things that have no live status.
- No coloured edge stripes on cards or rows.
- No gradient or glow backgrounds behind text, and no glass blur panels.
- No icon in front of every heading or list item.
- No badge or chip that says what the heading already says.
- No card around a single line of text; no card inside a card.
- No filler hero text ("Welcome to ...", taglines) where the content can start.
- No placeholder art or emoji where the project has real assets.

## Tokens
- the game's own: see the art index

## Art index
- `gametex/` index; designs start here

## Approved refs (design-critic gets at most 3)
- none yet
