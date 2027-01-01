AI Slop FM 0.5 Crystal • Windows x64 • English test build
Created by Bruno Maia Giordano | Site: https://github.com/BrunoMaiaGiordano/AI-Slop-FM

Extract the ZIP into a writable folder and run AI_Slop_FM.exe. No installer or compiler is needed to run it. This build is unsigned. Windows supplies its own context menus, folder picker and system buttons in your Windows language.

Navigation
Home shows the drives in This PC. Control opens Control Panel. Enter a folder path in the address bar or pass a folder as the first command-line argument.
Alt+Left / Right / Up   Back, forward, parent folder
Ctrl+T / Ctrl+W          Open or close a tab
Ctrl+Tab / Ctrl+Shift+Tab   Next or previous tab
Alt+P                    Quick Access, pinned folders and recent folders in this tab
Ctrl+D                   Pin or unpin this folder
Ctrl+H                   Toggle hidden files
F9                       Toggle the folder tree
F5                       Refresh
F1                       About, also available from Quick Access and the top-right logo
Ctrl+Shift+C / Ctrl+Shift+P   Open CMD or PowerShell here

Files and previews
Use Ctrl + mouse wheel to resize icons in folders and search results. Ctrl+1 switches between icons and Details. Extensions remain visible. Right-click empty folder space for View and Sort by (name, type or modification date). Right-click files for Windows Shell actions.
Theme offers a dark default, light gray or a local tiled image with three intensity levels. Favorites and settings are saved beside the executable in AI_Slop_FM.dat and AI_Slop_FM.fundo. Paths are absolute.

Search
Press Ctrl+F. Pick a folder, include subfolders or select all fixed drives. Combine name, extensions, type and date. Try beach -copy, "summer trip" or IMG_??.jpg. Enter jpg, png, mp4 in Extensions to match any of them. This searches names, not file contents. Stop keeps displayed results. Double-click a result to locate it. Search skips inaccessible folders and directory links and stops at 20,000 results. Some long paths may be unavailable.
Visible image and video results load thumbnails in the background. Video previews are still frames. Support depends on Windows thumbnail providers and codecs. Photos can also use Windows Imaging Component. Unavailable previews and offline placeholders keep file icons.

Rename
Select multiple files in a folder and press F2. Choose numbering, find and replace, prefix/suffix, case conversion, removal or insertion. Extensions are preserved by default. Check the preview before confirming. Conflicts block the operation. There is no undo after completion and rollback after a failure is best effort. Test on copies first.

Build from Windows CMD
Install a MinGW-w64 x64 toolchain with gcc and windres. Close the app and open CMD in this folder. For an MSYS2 UCRT64 installation in C:\msys64 use
set "PATH=C:\msys64\ucrt64\bin;%PATH%"
BUILD.bat

The C11 source was cross-compiled with warnings treated as errors. Search, sort and thumbnail scheduling were tested with simulated Windows APIs. Native Windows UI and media providers have not been tested here.

License
Code GPL v3 or later, see COPYING.txt. Crystal Project Icons by Everaldo Coelho, LGPL, see Crystal/CREDITOS.md and Crystal/LGPL-2.1.txt. Source https://github.com/niko-yanev/crystal-project
Icon images were packaged in multi-resolution ICO files. Edit app.rc and rebuild to replace them. Tree.svg is separate. The project author supplied the Genius artwork.
