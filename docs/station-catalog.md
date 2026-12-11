# Station catalog — data model and storage

Русская версия: [docs/ru/station-catalog.md](ru/station-catalog.md).


## Scope

The station catalog is a persistent, user-editable collection with exactly one
folder level. A folder contains stations; nested folders are not supported.
The first stage established the schema, validation and LittleFS persistence.
The second stage adds browser-based catalog management; OLED/encoder playback
integration remains a subsequent stage.

## Data model

- Folder: stable numeric ID and user-visible name.
- Station: stable numeric ID, owning folder ID, optional user-defined name,
  required stream URL.
- Folder and station order is the order of their entries in the corresponding
  arrays. Later management operations will reorder these arrays.
- The catalog stores the current folder and the last selected station by ID.
- IDs are stable across reorder and rename operations.

A station with an empty name is valid. Its display name is resolved in this
order: explicitly configured station name, stream `station_name` metadata,
then the stream URL. Metadata must never overwrite a user-defined name.

## LittleFS format

The catalog is stored in `/stations.json` as UTF-8 JSON, schema version 1.
The storage layer uses a temporary file and backup rename when replacing the
catalog. A malformed or unsupported catalog is rejected; it is not silently
formatted or replaced with defaults.

The initial catalog created on a blank installation contains one folder
(`Основное`) and the existing built-in station (`Наше Радио`). This keeps
the current radio station available when moving from the compile-time list to
the persistent catalog.

Initial limits: 32 folders and 128 stations. These are safety bounds, not
user-visible quotas.

## Invariants

- At least one folder must exist.
- Every station belongs to an existing folder.
- Every station has a non-empty URL.
- A station name may be empty.
- IDs are non-zero and unique within their entity type.
- Current folder must exist; current station may be unset or must exist.
- Removing a folder must be an explicit operation that first resolves what
  happens to its stations (move to another folder, move to a new folder, or
  delete them). No implicit station deletion.

## Web management API

- `GET /api/v1/catalog` returns ordered folders, stations and current IDs.
- `POST /api/v1/catalog/action` accepts URL-encoded actions:
  `addFolder`, `renameFolder`, `deleteFolder`, `addStation`,
  `updateStation`, `deleteStation`, `moveStation`, `reorderStation`,
  and `reorderFolder`.
- Folder deletion requires an explicit disposition: move stations to an
  existing folder, create a new folder and move them, or delete the stations.
- Station and folder reorder actions move an item one position within its
  own list. Station order is maintained independently for each folder even
  when stations from different folders are interleaved in storage.
- Folder names are limited to 48 characters; station names to 96; URLs to 512.
  URLs must use HTTP or HTTPS. Empty station names are allowed.

The web interface provides folder creation/rename/delete, station add/edit/
delete/move, and up/down ordering. The management API changes only the
catalog; playback selection and stream switching are connected in the
subsequent OLED/encoder integration stage.

## Interaction contract

- Short press during playback opens station selection in the current folder.
- Long press from station selection opens folder selection.
- Short press in folder selection makes that folder current and opens its
  station list.
- Long press in folder selection cancels and returns to station selection in
  the previously current folder.
- Selection inactivity timeout returns to playback of the currently playing
  station without changing the current folder or station.
- Long press during playback remains reserved for Bluetooth mode.
- Folder and station ordering are explicitly user-controlled.

## Implementation sequence

1. Data model, validation and LittleFS persistence.
2. Web interface: folder/station CRUD, ordering, moves and explicit folder
   deletion actions.
3. OLED/encoder navigation and inactivity timeout.
4. Persist current folder and selected station; integrate stream metadata
   fallback.
5. Verify radio playback, Bluetooth and OTA preservation of catalog data.
