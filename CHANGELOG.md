# Changelog

## 0.1.0-offline — December 15, 2026

- Add independent C11 streaming parser and per-printer FIFO collectors.
- Select and document a variable-length LF-delimited envelope for the author's six-FF/VT control-column semantics; this envelope is an implementation choice pending native integration review.
- Add automatic marker cuts, raw journals, decoded bodies, SHA-256 manifests, header/trailer print views, environment templates, CLI RIP and ncurses controls.
- Add 30 C parser cases and four real-process multi-LP separation tests.
- Keep filename-collision handling and crash recovery assumed and outside the separation harness. Automatic crash reconciliation is not implemented; ambiguous retained tails cause a fail-closed startup refusal.
- No SIM990/LPDSR patch, guest/configuration modification, alpha operation, upstream renderer code/font import or native acceptance.

Project direction/author: Frederico Carlos Wilhelms. Assistance: Academia Co-scientist / Academia.edu, GPT-6.1 Sol, remote headless Linux. See README for Dave Pitts/TI, Filip Pynckels, Matthew R. Wilson, Ralph Benzinger and historical-source credits. Source commits include the checks actually run; build outputs and test logs are not retained in the repository.
