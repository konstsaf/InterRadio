# Station catalog — model, storage and API

[Русская версия](ru/station-catalog.md) · [Architecture](architecture.md)

The catalog is a persistent editable list with one folder level. Nested folders are not supported. It is stored in LittleFS as UTF-8 JSON at /stations.json, schema version 1. Firmware limits: 32 folders and 128 stations.

## Data model

- Folder: stable non-zero numeric ID and name.
- Station: stable non-zero numeric ID, folder ID, optional user name and required HTTP/HTTPS stream URL.
- Order follows the persisted arrays; current folder and selected station are stored by ID.
- IDs remain stable across rename and reorder.
- Empty station names are valid. Display name precedence: user name, stream station_name metadata, then URL.

## Persistence and recovery

Updates use a temporary file and backup rename. If power is lost during replacement, the backup can be restored on startup. Invalid or unsupported catalogs are rejected; an existing catalog is not silently replaced with defaults.

On a blank filesystem firmware creates a starter folder and station. The repository file stations/stations.json is a sample catalog for import; current firmware does not automatically copy it to the device.

## Web API

- GET /api/v1/catalog — folders, stations and current IDs.
- GET /api/v1/catalog/export — download stations.json.
- POST /api/v1/catalog/import — multipart JSON import, maximum 96 KiB; validation completes before replacement.
- POST /api/v1/catalog/action — URL-encoded actions: addFolder, renameFolder, deleteFolder, addStation, updateStation, deleteStation, moveStation, reorderStation, reorderFolder and playStation. The playStation action selects the requested station and starts playback.

Validation: folder name 1–48 characters; station name 0–96 characters; URL 1–512 characters and HTTP/HTTPS only; maximum 32 folders and 128 stations. Failed imports leave the active catalog unchanged.

Folder deletion requires an explicit disposition: move stations to an existing folder, create a new folder and move them, or delete those stations. Reorder actions move an item one position within its own list.

## Web station selection

The Radio tab provides a folder dropdown and a list of stations in the selected folder. Selecting a station sends the playStation catalog action; the device switches playback and exits any encoder browsing mode. The currently selected station is highlighted in the list. The Stations tab remains the place for catalog editing and JSON import/export.

## Encoder interaction

Short press in playback opens stations in the current folder. Rotation previews stations; short press commits and starts the selected stream. Long press in the station list opens folder selection. In folder selection, rotation previews folders, short press confirms, and long press cancels and returns to the previous folder's station list. Ten seconds idle returns to playback without changing the playing station. Browsing a folder does not change the current folder until confirmed. An empty folder does not stop the current stream.

Long press during playback is reserved for a future Bluetooth mode; Bluetooth audio is not implemented.
