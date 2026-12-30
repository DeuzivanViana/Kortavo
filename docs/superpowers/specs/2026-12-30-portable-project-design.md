# Stage 5: a project in one file

Asked for by Deuzivan on 2026-12-30: go on with a project on another device and lose nothing.

**What it does.** "Take to another device" in the menu of a project, or "Take along" in the utilities of the editor, makes one `.kortavo` file and offers to share it or to save it. "Open a file" on the first page makes a project of it. Opening it twice gives two projects.

**The file** is a plain tar: `project.json`, `cover.png`, then `media/1.mp4`, `media/2.wav` and so on. Only media that a clip uses goes in, with the original of a reversed video. Small preview copies are left out, since each device makes its own. Settings of the app (theme, speech models) belong to the device and stay there.

**Approaches considered.** Zip needs a library, and compressing video gains nothing. JSON with the media in it would have to fit in memory. Tar is a few lines, streams files of any size, and any computer opens it when all else fails.

**A file from somebody else is not trusted.** Lengths and check sums are looked at, links are ignored, and only names that the project itself lists, directly in `media/`, are written. What is damaged, cut or cancelled leaves nothing behind.

**Room.** Packing makes a copy of the media, and says so when there is no room for it. The last package is deleted when the next is made.
