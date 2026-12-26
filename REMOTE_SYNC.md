# Remote database synchronization

EasyCredentials backports the command-based remote sync interface from KeePassXC 2.8. It works with existing KDBX databases and does not require a new database format.

1. Open and unlock your local database.
2. Open **Database → Remote Sync → Setup Remote Sync**, or **Database Settings → Remote Sync**.
3. Create a named configuration with a download command and, optionally, an upload command. Each transfer command or its standard input must contain `{TEMP_DATABASE}`. This placeholder is replaced with the path of a temporary encrypted KDBX file.
4. Set a timeout that allows the connection and transfer to finish, for example 60 seconds for an Internet connection. Save the configuration, accept the database settings, and save your local database.
5. Select the configuration from **Database → Remote Sync**.

## Automatic synchronization

On the device that will run the commands, edit the appropriate profile, enable **Automatically sync this profile on this device**, and choose a refresh interval (5 minutes by default). Click the profile's **Save**, accept the database settings, then save the database. Both download and upload commands are required for automatic synchronization.

Only one profile per database can run automatically on a device. Approval and the interval are stored locally, independently of the encrypted profiles shared with other computers. Receiving a profile from another device does not enable automatic command execution. Changes to the approved transfer commands, their input, or timeouts disable automatic execution until the profile is reviewed and enabled again locally.

- Unlocking starts a background check while you browse. Opening an entry or group editor (including create and clone) joins any active check or reuses a successful check for 30 seconds. After that it checks again. If the check and full download both fail, editing pauses. Disable automatic sync to deliberately edit offline.
- A successful local save queues a full download/merge/upload after the save has finished. Internal synchronization saves do not trigger another upload. Upload failure leaves a persistent pending flag and retries the full merge workflow at the configured interval while unlocked and idle. Saving again, manually synchronizing, or unlocking later also retries. Unsaved edits pause the retry until they are saved.
- Periodic refresh runs only while the database is unlocked, in the main view, and has no unsaved or pending upload changes. A changed database is downloaded in the background and merged without uploading. The application briefly disables input during the merge. Locking, switching databases, changing settings or making edits invalidates outstanding results.
- Automatic saves and remote merges preserve encrypted history under the database's `backups` directory. The latest 100 history files for that database are retained; unrelated backups are not removed. A history backup failure stops the save/merge instead of overwriting the previous file. An unchanged periodic download does not rewrite the local database.

Automatic synchronization still transfers whole KDBX files. It does not add a server-side lock or atomic multi-device transaction: two devices synchronizing simultaneously can still race. Local history does not replace an independent offline backup.

The commands and input use the same `KPXC_REMOTE_SYNC_SETTINGS` metadata key and JSON fields as KeePassXC 2.8. Configurations stay inside the encrypted database. A shared database can contain separate Windows and macOS configurations with the appropriate local paths for each device.

## Optional SHA-256 checks

The first successful transfer records two SHA-256 values in device settings. One identifies the local file and the other identifies the encrypted bytes downloaded or uploaded. Saving a KDBX can change its bytes even when entries match. Restoring a different local file, changing the approved profile or having pending edits forces a full transfer. Manual synchronization and pending uploads always download and merge first.

For subsequent checks the application runs the approved download command with `EASYCREDENTIALS_CHECK_SHA256=1` in the child process environment. A compatible helper downloads the server digest into `{TEMP_DATABASE}` instead of the KDBX. Return 64 hexadecimal characters with an optional newline. For example, select the SFTP source inside the download branch of your existing helper using one of these snippets.

PowerShell on Windows

```powershell
$source = '/vault/database.kdbx'
if ($env:EASYCREDENTIALS_CHECK_SHA256 -eq '1') {
    $source = '/checksums/database.kdbx.sha256'
}
```

Shell on macOS

```sh
source_path=/vault/database.kdbx
if [ "${EASYCREDENTIALS_CHECK_SHA256:-}" = 1 ]; then
    source_path=/checksums/database.kdbx.sha256
fi
```

Use the selected path in the SFTP `get` command. Have the server publish the digest by atomic rename in a directory readable only by the intended clients and writable only by the server. Refresh it on database replacement and periodically reconcile it. A stale digest can delay detection until the server catches up. Use manual sync to force a refresh.

A matching digest skips the database download and merge. A changed, missing or malformed digest triggers a full download. Older helpers can keep returning a KDBX. The application hashes that download and reuses it if a merge is needed. The digest is a cache hint. The database key and root identity are still checked before merging.

## Transfer commands

Commands are launched directly as programs, without a command shell. Quote paths that contain spaces. To use a script, invoke its interpreter explicitly, such as `powershell.exe ... -File "C:/private/sync.ps1" -Action Download -Database "{TEMP_DATABASE}"` on Windows, or `/bin/sh "/Users/me/.config/vault/sync.sh" Download "{TEMP_DATABASE}"` on macOS. Use the equivalent `Upload` command to transfer the merged file back.

SFTP is a suitable transport. Use a dedicated account that only has access to the vault directory, a separate SSH key for each device, and a pinned SSH host key. Keep transport credentials in private local files or an SSH agent; a database must not require its own unlock password to retrieve its transport key. An upload helper should transfer to a separate remote filename and rename it only after a successful upload, so an interrupted upload cannot truncate the current remote database.

## Merge and failure behavior

Synchronization downloads the remote file into a private temporary directory, opens it with the current database key, verifies the root-group identity, and merges both directions using the existing KeePassXC merger. The merged local database is saved before the merged transfer file is uploaded. Local changes are retained if uploading fails. A failed download, incompatible key, or unrelated database stops synchronization before either database is written. Temporary transfer files are removed when the operation finishes. The application window remains disabled until the operation finishes, even if the progress dialog is dismissed.

A configuration with an empty upload command downloads and merges into the local database only. Upload-only configurations are rejected because they cannot incorporate remote changes safely. Initial provisioning of an empty server should be done with your SFTP client or upload helper once, before using remote sync.

Both databases must use the same master password, key file, and hardware-key configuration. If their credentials differ, unlock the other copy separately and use the existing manual merge workflow to reconcile it.

## Security and concurrent edits

The server stores encrypted KDBX files. It does not need the database master password or the key file used to unlock the database. Use a strong, unique master password and retain a separate offline backup. Store any database key file outside the synchronized server directory.

Run only configurations you created or reviewed: transfer commands execute with your operating-system account's privileges. Profiles are manual by default; automatic execution requires explicit approval on each device as described above.

The complete download/merge/upload operation is not an atomic transaction. If two devices synchronize simultaneously, one upload can overwrite changes uploaded by the other after its download. Synchronize before editing and again after saving, and wait for one device's operation to finish before starting on the other. Keep server-side version history outside the transfer account's permissions so accidental overwrites and deletions can be recovered. Remote replacement by rename protects against partial uploads, but does not eliminate this concurrency limitation.
