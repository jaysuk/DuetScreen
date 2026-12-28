# Backing up the screen

**Settings > Backup** keeps the screen's layouts and settings on the Duet backup server (`backup.duet3d.com`), and puts them back, on this screen or another.

## Signing in

Type the email and password of your Duet3D forum account and press **Sign in**. The screen keeps the token the server gives it and your user name, never the password. The token lasts about 60 days; after that the screen asks you to sign in again. **Sign out** forgets it.

## What is in a backup

| Included | Not included |
|---|---|
| Layouts made or changed on the screen | Printer address and password |
| Saved layouts | Wi-Fi and other networks |
| Theme, size, font, icons and the other display and control settings | Developer and debug settings |
| Language and brightness | Plugins and bundles copied onto the screen by hand |

## Backing up and restoring

**Back up now** sends a new backup. The list shows the screen backups of your account, newest first, with the date (UTC) and the name of the printer the screen was connected to.

**Restore** asks first. The layouts made on the screen become the backup's, saved layouts in the backup are added, and its settings replace the current ones. Restart the screen afterwards so that every setting applies.

The screen never deletes a backup. Its backups are kept apart from the printer configuration backups made by the DWC plugins, under the board's ID followed by `-screen`.

## If it can't reach the server

The screen checks the server's certificate, so its date and time must be right. Check those and the network connection.
