# Backup, restore, export, import

Use **All notes > Backup and export**.

## Back up everything
*Back up everything to a file...* writes one `QuickNotes-backup-<date>.tar.gz` containing a consistent copy of the
database (notes, settings, reminders, recording list), all voice recordings and all background pictures, plus a
`MANIFEST.txt`. It is safe to do while you are working. The file is an ordinary gzip-compressed tar archive;
you can open it with any archive tool. It needs the `tar` program (present on every normal Linux system).

## Restore
*Restore from a backup file...* first **checks** the file (only a Quick Notes backup is accepted; unsafe file
paths and links are refused; the database must be intact and not from a newer program). If it is valid you are
asked to confirm. Quick Notes then closes; **start it again to finish**. At that start your current data is moved
to a folder `before-restore-<date>` inside the data folder (nothing is deleted) and the backup takes its place.
A restore replaces **all** current notes and recordings. If something goes wrong while applying, the previous
data is put back.

## Export as text files
*Export notes as text files...* creates a folder `QuickNotes-export-<date>` with one sub-folder per note window
and one `.txt` file per note (UTF-8). Recordings attached to notes are copied next to them; recordings not
attached to any note go to a `Recordings` folder. Trashed notes are not exported. Exports are for reading in
other programs - use **Backup** if you want to be able to restore everything.

## Import text files
*Import text files...* reads `.txt` and `.md` files from a folder you choose (not sub-folders; at most 500 files
of up to 1 MB, valid UTF-8) into a **new window** named "Imported <date>". Other files are skipped and counted.
Your original files are not changed.

## From a terminal (programs closed)
    quick-notes --backup FILE.tar.gz
    quick-notes --restore FILE.tar.gz     (checks, then applies immediately)
    quick-notes --export FOLDER
    quick-notes --import FOLDER
Close the program before using these. Exit status 0 means success.
