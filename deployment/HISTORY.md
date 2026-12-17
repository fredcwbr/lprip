# Grouped History — version0.5.0

December 17, 2026 · Frederico Carlos Wilhelms  
Assistance: Academia Co-scientist / Academia.edu, GPT-6.1 Sol; remote headless Linux.

## TUI

Press **h** on the main TUI screen. History opens immediately; the former “after job token” prompt is no longer used here.

The default is **date groups DESC**, and **jobs inside every date DESC**: newest date first, newest time first. The header shows both current directions.

| Key in History | Action |
|---|---|
| `d` | Toggle date-group order DESC ↔ ASC; leave within-date order unchanged |
| `t` | Toggle time order within every date DESC ↔ ASC; leave date-group order unchanged |
| `n` / Page Down | Next page of up to32 jobs |
| `b` / Home | First page |
| `r` | Refresh from the first page, preserving both order choices |
| `j` / Down, `k` / Up | Scroll the current page |
| `q` / Esc | Return to the main screen |

The `d` and `t` choices persist while this TUI process remains open, including closing/reopening History or selecting another printer. A new TUI starts DESC/DESC. They are not written into config or job files. Changing either direction resets paging/scrolling to the first page. The within-date setting applies to every group, not just one selected date.

Date headings are explicit, for example `=== 2026-12-17 UTC ===`. Each job row retains the complete UTC timestamp, full job token and READY-marker indication. A date group may span pages; its heading is repeated on the next page. History sorts all available records before selecting a page; it does not merely sort each old token-ordered page.

To inquire about a job, return with `q`, then use the main screen's `i` and its job token. Main-screen cut/abort controls are unchanged. `r` inside History is refresh, not a report cut.

## Timestamp rules

Use the existing recorded timestamp: report `host_seal`, abort `host_closed`, or older report `host_start` if seal time is unavailable. Unknown/unreadable dates form a final **Unknown date** group in either direction. File mtimes and today's time are never substituted. Jobs with identical timestamps use ascending job token as a deterministic tie-break.

No saved job or manifest is rewritten/migrated. Grouping is per selected printer. Jobs that appear ahead of an existing page cursor during browsing become visible on refresh; this is a live view, not a frozen history snapshot.

## CLI / compatibility

```sh
# Both defaults are descending:
lprip history
# Oldest date first, newest time first within each date:
lprip history --date-order asc --time-order desc
# Newest date first, oldest time first within each date:
lprip history --date-order desc --time-order asc
```

These use normal configured root/printer defaults; `--printer LP02` selects another printer. The response is JSON with status HISTORY, date/time order, jobs carrying date/timestamp/token metadata, and a `next` cursor. Pass that cursor as the single positional argument with the **same** two direction options for the next page. Changing directions requires starting without a cursor; incompatible/malformed cursors are rejected.

The wire command is `HISTORY\tDESC\tASC\tCURSOR\n` (empty CURSOR for page1); bare HISTORY defaults DESC/DESC. It is forwarded through managed LP01 to the collector. The collector scans saved metadata and keeps only the best32 rows for each page, bounding selection memory. Large archives are rescanned per page; no throughput claim or persistent index is introduced.

Existing `lprip list` / LIST keeps its original job-token ordering and cursor format for compatibility. History grouping does not change inquiry, cut/abort/resume, passive native framing, renderer output, simulator or media. Use matching rebuilt client/server versions.

## Validation scope

The6 grouped-history checks cover all4 independent order pairs across multiple pages, stable ties, unknown-date pages, default ordering, legacy LIST compatibility, invalid cursors/options, empty histories, printer isolation and unchanged saved metadata. Two checks run actual ncurses sessions for toggles/session preferences and page/reset navigation. The existing native ncurses test checks HISTORY through the managed service. Full strict/UBSan and installer results are recorded in source commits/delivery24. No alpha execution, collision/crash/replay or new consistency acceptance is implied.
