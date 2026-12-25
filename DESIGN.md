# Design: eden-duo-companions
render: python ~/personal/eden-duo-build/acnh-v3/lab/lab.py --all --out .senti/render

## Rules (each answerable yes or no from a render)
- No card reads as a table: no ruled rows of label/value pairs; values sit in game-styled panels with art. source: "I like what's shown on the wardrobe card but again it kinda looks like a spreadsheet. we need it to be designed better" (2026-12-07, 9-replay #10)
- Every image, frame, font and animation comes from the game's own assets (gametex/ index), none drawn or stand-in. source: "again make sure everything is done using REAL game assets and styles and animations and stuff" (2026-12-07, 9-replay #12)
- Every button, tab and filter chip carries the game's stripe texture, on every colour. source: owner 2026-12-03 (all buttons get texture); lost on filter chips once (2026-12-08)
- Paper grain only where the game itself uses paper (Critterpedia sheet, notebook, DIY recipe, pinned notes, critter cards), and clean, never dirty; never on buttons, rows, boards or cloth. source: owner 2026-12-03
- Sheets that lie on top of a page keep the stitched seam. source: owner 2026-12-03 (liked the stitching); lost twice before
- No two borders close together, no coloured box with its own line inside a card; at least 18 px inside every card. source: owner 2026-12-03
- The map is the focus: no heavy wooden board behind it, and no ticks or marks drawn on it. source: owner 2026-12-03, 2026-12-07
- Panels are light themes close to the cream, sized to the content they expect; no new structures, nothing too colourful or distinct. source: owner 2026-12-02
- No filler: when there is not enough to show, the panel shrinks instead of padding. source: owner 2026-11-30; narrowed 2026-12-16 for the villager card: it keeps one shape ("B"); its spare space is not filled with pattern (see the 12-16 10 AM rule below)
- One text size per line (never a small label beside a big value on one line), from four sizes in all. source: owner 2026-12-06, 2026-12-07
- Not over-styled: no ribbons on tickets, tilted tickets or extra plates; the island-name ribbon is the one ribbon. source: owner 2026-12-07
- A villager at home shows a small bare face at the house's corner, never a house behind or on the face; outdoor badges are never fanned. source: owner 2026-12-02
- An outdoor badge's point stays on its villager: badges may overlap each other, the player pin and icons; only two on almost one spot part sideways, by at most half a badge each. source: owner 2026-12-20 ("I go there and they're not there ... when I get close to someone, they move, their icon moves across the screen"), replacing the 12-02 "stand side by side" part
- One mark means one thing: no icon reused for two meanings. source: owner 2026-12-03
- No empty bands: a card fits what it holds in every state; when a row goes away the card closes up or the space goes to something worth showing, never a gap. source: owner 2026-12-15 (talk card: "empty space ... the friendship thing being missing just adds a lot of empty space")
- No fact every player already knows (what a character's job is, "rates your island"); when a screen has too little left to show, its form changes, it is not filled. source: owner 2026-12-15
- One format per kind of information: a pinned row with icon, header and subheader is not reused for dates, yes/no states or collection status; each kind gets the form that suits it. source: owner 2026-12-15 ("the same format being used in different contexts too often ... it just looks ridiculous")
- Special characters (Isabelle, Tom Nook, Resident Services and the like) have their own screen, not the resident card. source: owner 2026-12-15
- The small leaf ornament never overlaps anything and never floats apart from what it marks; as built (12-15) it fails this on every screen. source: owner 2026-12-15 ("it overlaps a ton ... the leaf thing just floating there next to at home")
- No friendship hearts or friendship numbers anywhere; a friendship level named from the game's own breakpoints is allowed. source: owner 2026-11-30, narrowed 2026-12-15

- One card, one shape: the villager card keeps the same layout (tall poster, photo and poster side by side) in every state; only what is inside changes. source: owner 2026-12-16 ("B")
- Every layout change is designed with its animation: how parts enter, and what moves when a state changes. source: owner 2026-12-16 ("also think about how the animation will look for this stuff")
- Animations and transitions have personality and feel like Animal Crossing (the game's own bounce, squash and timing), on every screen and every transition. source: owner 2026-12-21 ("work on improving all the animations. more personality, animal crossingy, etc. and all transitions too")
- No pattern or decoration filler in a card's spare space; the 12-16 pattern fill was rejected ("I really don't like how you filled the empty space ... it looks really bad", "shitty design filler"): the space goes to real content or the card fits what it holds. source: owner 2026-12-16 10 AM
- Page header: the pill at its 12-15 size, no leaf, the title at one size; a subtitle only where it helps (the calendar's date yes; "A resident of ...", "Tom Nook's desk" no); no white chip behind the Pockets count. source: owner 2026-12-16 ("the size from now without the leaf and then the text size from version 1")
- Home's cards are designed, not bare icons on cream: with the coloured inner boxes gone, the checklist gets stitching or other game design so it does not read plain. source: owner 2026-12-16 ("it's just being icons everywhere it just looks a little off")
- The bar under the map keeps its dashed dividers between rows. source: owner 2026-12-16 ("bring back the [dashed] lines")
- Tool moments (fishing, bugs, diving, digging, rocks, trees, watering) never take over Home; Home changes rarely. source: owner 2026-12-16
- Every row of Home's event list under the map (event day, visitors, birthdays) opens the big full-screen panel that Toy Day opens, with its frame, header and close; no small sheet on the side. With nothing worth showing, nothing opens. source: owner 2026-12-17 ("lets ditch the small thing on the side and use the big panel for everything I liked how ehat looked better"), replacing the 12-16 rule that made these a sheet on the right
- On the catch card the critter and whether the museum has it lead (the museum's green border and icon); a progress bar never leads a moment. source: owner 2026-12-16 ("the main focus is on the bar and the bar doesn't really matter in the moment")
- Every visiting merchant gets the "looking at" card (Leif, Jolly Redd, C.J., Flick and the like). source: owner 2026-12-16
- A shop screen shows what is sold, not what the shopkeepers wear; a shopkeeper gets no talk screen of their own, the shop screen stays. source: owner 2026-12-16 (Able Sisters, Mabel, Timmy and Tommy)
- The notebook is drawn on the game's real paper. source: owner 2026-12-16 ("i liked the old notebook page with the real paper")
- Every screen is designed to the level of the most designed pages (talk card, Home, Cranny, Leif's looking-at card): content split into containers with borders, the game's icons, even spacing; never text listed in rows. source: owner 2026-12-16 ("these ones just have text listed in a row, and it doesn't look they're spaced very well ... the other pages have a lot of borders and nice icons and containers split up")
- A character's picture (villager, Blathers, shopkeeper) is framed and built into the design like the villager card's poster, never a bare picture placed on a card. source: owner 2026-12-16 ("I don't want it to look just like a PNG we put there, but I want it to look like designed and built in")
- Text and icons sit exactly: an icon and its text on one tag or plate share one centre line and are centred in it; a tile's name, detail and price sit at even gaps (no big hole between name and price, nothing crowding an edge). source: owner 2026-12-16 1 PM ("the icons and text are weirdly placed on the labels"; "the names and the prices are weirdly spaced"; "that text stuff should be solved everywhere"; owner 2026-12-17: "a lot of icons and stuff are messed up, not centered in their containers ... a lot of things are just like slightly misaligned")
- Top buttons (clock, Pages, Island) are one line each, alike: no date or weather crammed under the time, icons on all or none, the arrow at least 18 px from the button's edge. source: owner 2026-12-16 2:45 PM ("way too busy ... too cramped. I think just get rid of the date and the weather. Make it one line like the other one"; "the right arrow is too close to the edge"; "the other ones don't have an icon")
- A fact with nothing to say is not shown ("Its price Free" looks ridiculous); a progress bar draws as one clean bar, never a tapered or broken shape. source: owner 2026-12-16 2:45 PM
- Critterpedia time bars run midnight to midnight; a night critter's hours (11 PM to 4 PM) draw as two pieces, each with a small mark at the midnight end saying it carries on past midnight. source: owner 2026-12-21, picked "A" (option 1, starting at 5 AM, still split the Pill bug, and no single start hour keeps every critter in one piece)
- An icon on a wooden button is drawn in the button's cream ink straight on the wood, centred on the plate's face, as tall as the button words beside it; never in a white disc on the plate (the Pages chooser's Look gear). source: owner 2026-12-16 ("this needs to be fixed", with a crop of the gear). DIY recipes button: the plain cream silhouette (owner 12-17: "plain")
- The player off the map shows as a warm gradient glow along the map's edge nearest them, sliding along it as they move, with an arrow in it pointing where they are; no text label plate on it. source: owner 2026-12-17 ("I think we just need something on the edge that shows you're like off-screen with an arrow point thing there, kind of like a gradient thing at the very edge that moves up and down, and then like an arrow"; labelled pin and chip options A and B rejected: "Honestly, all of those are kind of. I'm not a fan"; the glow is a soft wash, toned down: "tone down the glow and then its fine" (2026-12-17, round 5))
- The talk card takes the long form of each fact when there is room (talk card design A: the birthday as a calendar leaf with the countdown, friendship with each step mark named, the hobby large, and the photo and poster slots under the facts, a slot not yet given drawn as a faded picture of it named "No photo yet" / "No poster yet"), and falls back to one line per fact when the column is full; the column is packed, never spread. source: owner 2026-12-21, picked "A" from the talk card tournament (concept 2, "Long form when there is room"; the crops the owner picked from, ~/personal/eden-duo-build/acnh-v3/context/redesign-1216/tourney-talk/judge/owner-ADtext-*.png, show the faded pair)
- When the daily panel (events, visitors) sits at the bottom of the Home map card, the island is centred in the space above it; the panel has an X that closes it, and the map then eases down to the centre of the whole card. source: owner 2026-12-21 ("make it so the map is vertically centered when theres stuff at the bottom (the daily stuff) and allow us to X it out with a smooth transition for movin the map back down")
- The panel under the map on Home carries one small control: its X. The X is a bare white glyph like the old arrow, with no disc or fill behind it (by day the dark ink of the panel); its rows have no arrow (they still open on a tap), and no icon floats in the middle of a row. source: owner 2026-12-25 ("a clock icon in the middle of the Toy Day thing ... off-center and weird"; "I don't think they need the arrow anymore ... the arrow and the X button both is, like, too much, and the X button shouldn't be-- have that background color on it ... It stands out too much. It should just look like the ... no background with the white, like the arrow")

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
