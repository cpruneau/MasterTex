# MasterTex live collaboration — plan

Status: phase 1 in progress (December 2026).

## Decisions

| Question | Decision |
|---|---|
| Must collaborators edit while the owner's MasterTex is closed? | **Yes.** The shared project lives on an always-on **hub**, not on the owner's Mac. |
| Relay / server | Assume one is available (university machine or small VPS). The same hub program also runs inside MasterTex for sessions on a local network. |
| Reviewer role | **Suggestions and comments only.** Their edits are always Track Changes suggestions; only owner and authors accept or reject. |
| Identity | Invitations go to an **email address**; the accepting device's key (in the Keychain) becomes the identity. Email verification by a server can come later. |

## Architecture

```
 MasterTex (owner)        MasterTex (author)        MasterTex (reviewer)
   editor ⇄ Yrs doc         editor ⇄ Yrs doc          editor ⇄ Yrs doc
        \                         |                        /
         \---- TCP (later TLS / WebRTC + relay) ----------/
                                  |
                        mastertex-hub (always on)
                 holds every file of the project as a Yrs document,
                 merges and relays changes, stores them on disk,
                 (phase 2) checks each change against the sender's role
```

- **Merging concurrent edits:** Yrs (Rust core of Yjs) through its C interface (yffi). Each text file of the project is one Yrs document with one text. Positions are counted in UTF-16, like Qt.
- **Undo:** for live files, Edit > Undo uses Yrs' undo manager limited to the local user's changes, so ⌘Z never undoes a collaborator's typing.
- **Review markers** (`%From:` / `%Comment:`) are ordinary text and travel unchanged.
- **Offline:** each MasterTex keeps its Yrs state on disk. Edits made offline merge automatically when the connection returns.
- **Files that are not text** (figures) are copied from the hub when joining.

## Roles

| Role | Can do |
|---|---|
| Owner | Everything; invite, remove, change roles. |
| Author | Edit text, add/remove/rename files, accept/reject suggestions, comment. |
| Reviewer | Suggestions (always tracked) and comments only. |
| Reader | Read the live text. |

Enforcement on the hub (phase 2): a reviewer's change is accepted only if rejecting all of it gives back the previous text exactly; readers' changes are refused; file operations need author or owner.

## Phases

1. **Live sync engine (now).** Yrs in MasterTex; editor ⇄ Yrs; the hub (inside MasterTex and as `mastertex-hub`); joining a session mirrors the project into a local folder; offline edits merge on reconnect; local-only undo. No login yet: trusted network only.
2. **Identity, invitations, roles.** Device keys, signed invitations by email, Collaborate › Manage Collaborators dialog (invite, remove, change role, status), role checks on the hub.
3. **Internet.** TLS / end-to-end encryption, relay deployment guide, WebRTC direct links (libdatachannel) where possible.
4. **Polish.** Collaborators' cursors and selections in their colors, presence, read-only banner, adding/renaming/deleting files remotely, conflicts with Git pulls and edits on disk.

## Menus (target)

Collaborate: Host Live Session…, Join Live Session…, Leave Session, Session Info…; (phase 2) Share Project…, Manage Collaborators…, Join from Invitation….

## Protocol (phase 1)

Length-prefixed frames over TCP. Messages: `HELLO` (name, client id, protocol version) → `WELCOME` (project name, master file, file list); `SYNC1` (path, state vector) ⇄ `SYNC2` (path, missing changes); `UPDATE` (path, change) relayed to the others; `FILE` (path, bytes) for figures; `PEERS` (who is connected).
