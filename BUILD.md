# Building LupusFix

Use Visual Studio 2022 with the x64 C++ tools and PowerShell. Check out [RE-UE4SS at 17e30d5c](https://github.com/UE4SS-RE/RE-UE4SS/tree/17e30d5c) with the Unreal submodule initialized and headers generated. Use the matching Shipping x64 UE4SS.dll.

Run from the repository root with your local paths.

```powershell
./build.ps1 -Ue4ssSource C:/src/RE-UE4SS -Ue4ssDll C:/game/ue4ss/UE4SS.dll
```

The script downloads missing dependencies into `build/`. To use local checkouts, pass `-ImGuiSource`, `-FmtSource`, `-TextEditSource`, `-ZydisSource` and `-MinHookSource`. The output is `dist/LupusFix.zip`.

## Testing

The build runs routing tests. If SAOFB-Win64-Shipping.exe is in the parent directory of ue4ss, it also verifies game signatures and tests the hook on a copy of the function entry.

For gameplay testing, start offline and equip two Lupus rifles. Check UE4SS.log for `Paired burst hook ready` on startup and `First dual Lupus dispatch` when firing. These messages confirm routing only.

- With at least six rounds and no ammo-saving effects, tap fire once. Expect three pairs and six rounds spent.
- Test sustained fire, a single remaining round, reloads and weapon swaps.
- Compare with and without HighFPSFix. Single-wield Lupus should fire three rounds and other dual burst rifles should still alternate.

The mod targets the local player in standalone or as listen host. It leaves memory chips and per-hand damage unchanged.
