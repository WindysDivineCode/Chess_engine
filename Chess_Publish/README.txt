Chess game runtime package

Run chess.exe from this folder for local play. Keep the pieces folder and the DLL files beside it.

Online two-player play:
- On one computer, run: chess.exe host
- On the other computer, run: chess.exe join <host IPv4 address>
- The host plays White. Both computers must be able to reach each other on TCP port 5555. For computers on different networks, the host network may need port forwarding and firewall access.

Included runtime DLLs:
- libraylib.dll and glfw3.dll (graphics and windowing)
- libstdc++-6.dll, libgcc_s_seh-1.dll, and libwinpthread-1.dll (compiler runtime)

Windows system DLLs and the Windows Universal C Runtime are provided by Windows and are not included.
This package contains the executable and runtime assets only; it does not contain the C++ source files.
