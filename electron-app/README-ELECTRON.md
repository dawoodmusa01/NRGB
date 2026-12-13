# N/RGB — Electron build (v1.0.0)

Bolt (Next.js) design ko Electron Windows app mein convert kiya gaya hai.
Design bilkul waisa hi hai jaisa Bolt project mein tha — v1.0.0 mein
design change nahi hua.

## Chalana (development)
npm install
npm run build
npm run electron

## Windows build
Windows par: `powershell -ExecutionPolicy Bypass -File .\build-windows.ps1`
(NSIS installer + portable exe, dist/ folder mein).
Linux par electron-builder se win-unpacked portable folder ban sakta
hai, lekin NSIS installer target ko wine32 chahiye — installer is
liye Windows par banta hai (blocker final report mein documented hai).

## Neuro Engine integration
UI asal Neuro Engine (backend) se juda hai: Electron main process `backend/nrgb-backend.exe`
ko spawn karta hai (packaged app mein `resources/backend/` se, dev mein
`project/backend/` se) aur stdin/stdout par line-JSON mein baat karta hai.
Neuro Engine protocol 1.0: `ping` / `detect` / `getCapabilities` /
`getDevices` / `getEffects` / `apply` / `restore` / `custom-apply` /
`getStatus` / `getConflicts` / `releaseOwnership` / profile operations.
`ping` version + protocolVersion + operations list report karta hai.
Read-only operations koi lighting command nahi bhejte;
`releaseOwnership` sirf local selection/ownership chhodta hai, lighting
waisi hi rehti hai, halt/safe-mode clear nahi hota.
Renderer ko sirf `window.nrgb` API milti hai (preload + contextBridge,
sandbox/contextIsolation on). Neuro Engine na mile ya crash ho jaye to app
"Controller not detected" state dikhata hai, crash nahi hota.
Test ke liye `NRGB_BACKEND_PATH` env se koi aur backend executable diya ja
sakta hai. Windows build mein `backend/` folder electron-builder
`extraResources` se portable/installer ke saath jata hai.

Backend ka editable source is project ke saath `backend-src/` mein
shamil hai (asal C++ backend, CMake + tests) — zip se backend dobara
build ho sakta hai; tareeqa `backend-src/BUILD-WINDOWS.txt` aur
`backend-src/build-windows.ps1` mein hai.

Honest status: ASUS motherboards only for now; MSI/Gigabyte/ASRock
detected-only, Colorful unknown, RAM detected-only/unsupported
(Corsair compatible only via iCUE, SDK bundled nahi, koi RAM command
nahi). Physical colour UNVERIFIED hai jab tak owner khud Apply test
na kare.
