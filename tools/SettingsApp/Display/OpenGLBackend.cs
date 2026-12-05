using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;

namespace IrisEngSettings
{
    /// The screens and their modes as the OpenGL renderer will see
    /// them, on any platform the engine runs on.
    ///
    /// SDL first, because the engine opens its window through SDL and
    /// so SDL's answer is the one that will be acted on -- and because
    /// SDL is the only one of these that speaks both X11 and Wayland.
    /// Wayland has no protocol for a client to ask what modes a
    /// monitor has; the compositor tells the toolkit, and here SDL is
    /// the toolkit.
    ///
    /// Then the system's own list, which is what SDL is reading when
    /// it answers: Windows' display settings here, and the kernel's
    /// /sys/class/drm on Linux. Neither is a fallback for a broken
    /// machine -- the engine links SDL statically and so leaves no
    /// shared library about for this program to load, so most machines
    /// reach one of them.
    ///
    /// This used to be the Linux backend and was chosen by platform.
    /// It is chosen by renderer now: what a player picks decides which
    /// list they are shown, because the numbers that get written are
    /// only meaningful to the renderer that will read them.
    internal sealed class OpenGLBackend : IDisplayBackend
    {
        private IntPtr _sdl;
        private string _name = "the system's mode list";

        public string Name { get { return _name; } }

        /* The OpenGL renderer reads neither, so there is nothing to
           offer and the window hides the controls rather than
           offering a choice nothing will read. */
        public bool HasDepthFormats { get { return false; } }
        public bool HasModeIndex { get { return false; } }

        public List<Adapter> EnumerateAdapters()
        {
            List<Adapter> sdl = TrySdl();
            if (sdl != null && sdl.Count > 0)
                return sdl;

            if (OperatingSystem.IsWindows())
            {
                List<Adapter> windows = FromWindows();
                if (windows.Count > 0)
                {
                    _name = "Windows' own display settings";
                    return windows;
                }
            }

            List<Adapter> drm = FromDrm();
            if (drm.Count > 0)
                _name = "the kernel's mode list";
            return drm;
        }

        // ---- SDL -------------------------------------------------

        private const uint SDL_INIT_VIDEO = 0x20;

        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        [return: MarshalAs(UnmanagedType.I1)]
        private delegate bool InitFn(uint flags);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        private delegate void QuitSubSystemFn(uint flags);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        private delegate IntPtr GetDisplaysFn(out int count);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        private delegate IntPtr GetDisplayNameFn(uint displayId);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        private delegate IntPtr GetModesFn(uint displayId, out int count);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        private delegate void FreeFn(IntPtr mem);

        /// SDL_DisplayMode, field for field as SDL3 declares it. The
        /// trailing pointer is SDL's own and is not read here.
        [StructLayout(LayoutKind.Sequential)]
        private struct SdlDisplayMode
        {
            public uint DisplayId;
            public uint Format;
            public int Width;
            public int Height;
            public float PixelDensity;
            public float RefreshRate;
            public int RefreshNumerator;
            public int RefreshDenominator;
            public IntPtr Internal;
        }

        private static readonly string[] SdlNames =
        {
            "libSDL3.so.0", "libSDL3.so", "SDL3.dll", "SDL3",
        };

        private T Fn<T>(string name) where T : class
        {
            IntPtr p;
            if (!NativeLibrary.TryGetExport(_sdl, name, out p))
                return null;
            return (T)(object)Marshal.GetDelegateForFunctionPointer(p, typeof(T));
        }

        private List<Adapter> TrySdl()
        {
            foreach (string lib in SdlNames)
                if (NativeLibrary.TryLoad(lib, out _sdl))
                    break;
            if (_sdl == IntPtr.Zero)
                return null;

            try
            {
                var init = Fn<InitFn>("SDL_Init");
                var getDisplays = Fn<GetDisplaysFn>("SDL_GetDisplays");
                var getName = Fn<GetDisplayNameFn>("SDL_GetDisplayName");
                var getModes = Fn<GetModesFn>("SDL_GetFullscreenDisplayModes");
                var free = Fn<FreeFn>("SDL_free");
                if (init == null || getDisplays == null || getModes == null || free == null)
                    return null;

                /* Video only, and on the thread this is called from,
                   which is the one SDL wants. */
                if (!init(SDL_INIT_VIDEO))
                    return null;

                int displayCount;
                IntPtr displays = getDisplays(out displayCount);
                if (displays == IntPtr.Zero || displayCount <= 0)
                    return null;

                var result = new List<Adapter>();
                for (int d = 0; d < displayCount; d++)
                {
                    uint id = (uint)Marshal.ReadInt32(displays, d * sizeof(uint));
                    var adapter = new Adapter
                    {
                        Ordinal = d,
                        Description = NameOf(getName, id, d),
                    };

                    int modeCount;
                    IntPtr modes = getModes(id, out modeCount);
                    if (modes != IntPtr.Zero)
                    {
                        /* An array of pointers to modes, not an array
                           of modes. */
                        for (int m = 0; m < modeCount; m++)
                        {
                            IntPtr one = Marshal.ReadIntPtr(modes, m * IntPtr.Size);
                            if (one == IntPtr.Zero)
                                continue;
                            var dm = (SdlDisplayMode)Marshal.PtrToStructure(
                                one, typeof(SdlDisplayMode));
                            adapter.Modes.Add(new DisplayMode
                            {
                                Index = adapter.Modes.Count,
                                Width = dm.Width,
                                Height = dm.Height,
                                RefreshRate = (int)Math.Round(dm.RefreshRate),
                            });
                        }
                        free(modes);
                    }

                    if (adapter.Modes.Count > 0)
                        result.Add(adapter);
                }
                free(displays);

                if (result.Count > 0)
                    _name = "SDL, the same list the game will see";
                return result;
            }
            catch (Exception)
            {
                /* Any version of SDL that does not answer the way this
                   expects is not worth arguing with: the kernel's list
                   is there and needs nothing. */
                return null;
            }
        }

        private static string NameOf(GetDisplayNameFn getName, uint id, int ordinal)
        {
            if (getName != null)
            {
                IntPtr s = getName(id);
                if (s != IntPtr.Zero)
                {
                    string text = Marshal.PtrToStringUTF8(s);
                    if (!string.IsNullOrEmpty(text))
                        return text;
                }
            }
            return "Display " + (ordinal + 1);
        }

        // ---- Windows ---------------------------------------------

        /// The display adapters and their modes as Windows reports
        /// them, which is where SDL gets its answer on Windows too.
        ///
        /// Not Direct3D's list: that one belongs to the other
        /// renderer, and its mode index is a value the other renderer
        /// stores and looks up again. This asks the system, as a
        /// window on an OpenGL context does.
        ///
        /// The adapter's own description is the card -- what the
        /// driver calls the hardware -- and that is what the window
        /// shows for a screen.
        private const uint DisplayDeviceAttachedToDesktop = 0x1;
        private const uint DmBitsPerPel = 0x40000;
        private const uint DmPelsWidth = 0x80000;
        private const uint DmPelsHeight = 0x100000;

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        private struct DisplayDeviceW
        {
            public uint cb;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string DeviceName;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)] public string DeviceString;
            public uint StateFlags;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)] public string DeviceId;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)] public string DeviceKey;
        }

        /// DEVMODEW, field for field. The two integers after dmFields
        /// are a union the printer side spells differently; for a
        /// display they are the position, and nothing here reads them.
        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        private struct DevModeW
        {
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string dmDeviceName;
            public ushort dmSpecVersion;
            public ushort dmDriverVersion;
            public ushort dmSize;
            public ushort dmDriverExtra;
            public uint dmFields;
            public int dmPositionX;
            public int dmPositionY;
            public uint dmDisplayOrientation;
            public uint dmDisplayFixedOutput;
            public short dmColor;
            public short dmDuplex;
            public short dmYResolution;
            public short dmTTOption;
            public short dmCollate;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string dmFormName;
            public ushort dmLogPixels;
            public uint dmBitsPerPel;
            public uint dmPelsWidth;
            public uint dmPelsHeight;
            public uint dmDisplayFlags;
            public uint dmDisplayFrequency;
            public uint dmICMMethod;
            public uint dmICMIntent;
            public uint dmMediaType;
            public uint dmDitherType;
            public uint dmReserved1;
            public uint dmReserved2;
            public uint dmPanningWidth;
            public uint dmPanningHeight;
        }

        [DllImport("user32.dll", CharSet = CharSet.Unicode, EntryPoint = "EnumDisplayDevicesW")]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool EnumDisplayDevices(string device, uint devNum,
                                                      ref DisplayDeviceW info, uint flags);

        [DllImport("user32.dll", CharSet = CharSet.Unicode, EntryPoint = "EnumDisplaySettingsW")]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool EnumDisplaySettings(string deviceName, uint modeNum,
                                                       ref DevModeW mode);

        private static List<Adapter> FromWindows()
        {
            var result = new List<Adapter>();

            try
            {
                for (uint d = 0; ; d++)
                {
                    var device = new DisplayDeviceW();
                    device.cb = (uint)Marshal.SizeOf(typeof(DisplayDeviceW));
                    if (!EnumDisplayDevices(null, d, ref device, 0))
                        break;

                    /* A device that is not part of the desktop has no
                       modes anyone can ask for -- a mirroring driver,
                       or a head with nothing plugged into it. */
                    if ((device.StateFlags & DisplayDeviceAttachedToDesktop) == 0)
                        continue;

                    var adapter = new Adapter
                    {
                        Ordinal = result.Count,
                        Description = string.IsNullOrEmpty(device.DeviceString)
                                      ? "Display " + (result.Count + 1)
                                      : device.DeviceString.Trim(),
                    };

                    AddWindowsModes(device.DeviceName, adapter);
                    if (adapter.Modes.Count > 0)
                        result.Add(adapter);
                }
            }
            catch (Exception)
            {
                /* Any of this failing leaves whatever was gathered.
                   The caller has another list to fall back to, and an
                   empty one is reported in the window rather than
                   thrown. */
            }
            return result;
        }

        private static void AddWindowsModes(string deviceName, Adapter adapter)
        {
            var seen = new HashSet<long>();

            for (uint m = 0; ; m++)
            {
                var mode = new DevModeW();
                mode.dmSize = (ushort)Marshal.SizeOf(typeof(DevModeW));
                if (!EnumDisplaySettings(deviceName, m, ref mode))
                    break;

                /* Only the true-colour modes. The engine's window asks
                   for eight bits a channel, so a palette mode is not
                   one it could take -- and the list is otherwise the
                   same sizes over and over at depths nothing uses. */
                if ((mode.dmFields & DmBitsPerPel) != 0 && mode.dmBitsPerPel != 32)
                    continue;
                if ((mode.dmFields & (DmPelsWidth | DmPelsHeight))
                    != (DmPelsWidth | DmPelsHeight))
                    continue;
                if (mode.dmPelsWidth == 0 || mode.dmPelsHeight == 0)
                    continue;

                /* Windows repeats a size once per depth and once per
                   orientation, so the same width, height and frequency
                   comes round several times. */
                long key = ((long)mode.dmPelsWidth << 40)
                           | ((long)mode.dmPelsHeight << 20)
                           | (long)mode.dmDisplayFrequency;
                if (!seen.Add(key))
                    continue;

                adapter.Modes.Add(new DisplayMode
                {
                    Index = adapter.Modes.Count,
                    Width = (int)mode.dmPelsWidth,
                    Height = (int)mode.dmPelsHeight,
                    /* 0 and 1 both mean "the hardware's default" here,
                       and neither is a rate to show or to store. */
                    RefreshRate = mode.dmDisplayFrequency > 1
                                  ? (int)mode.dmDisplayFrequency : 0,
                });
            }
        }

        // ---- the kernel ------------------------------------------

        /// Each connected output under /sys/class/drm has a modes file
        /// listing what the driver will set, widest first, one
        /// "<width>x<height>" per line. No refresh rate is there, and
        /// none is needed: the engine does not store one.
        internal static List<Adapter> FromDrm() { return FromDrm("/sys/class/drm"); }

        internal static List<Adapter> FromDrm(string root)
        {
            var result = new List<Adapter>();
            if (!Directory.Exists(root))
                return result;

            var cards = new List<string>(Directory.GetDirectories(root));
            cards.Sort(StringComparer.Ordinal);

            foreach (string card in cards)
            {
                string status = Path.Combine(card, "status");
                string modes = Path.Combine(card, "modes");
                if (!File.Exists(status) || !File.Exists(modes))
                    continue;
                if (ReadAll(status).Trim() != "connected")
                    continue;

                var adapter = new Adapter
                {
                    Ordinal = result.Count,
                    Description = Path.GetFileName(card),
                };
                var seen = new HashSet<string>();
                foreach (string line in ReadAll(modes).Split('\n'))
                {
                    string t = line.Trim();
                    int x = t.IndexOf('x');
                    if (x <= 0 || x == t.Length - 1 || !seen.Add(t))
                        continue;
                    int w, h;
                    if (!int.TryParse(t.Substring(0, x), NumberStyles.None,
                                      CultureInfo.InvariantCulture, out w)
                        || !int.TryParse(t.Substring(x + 1), NumberStyles.None,
                                         CultureInfo.InvariantCulture, out h))
                        continue;
                    adapter.Modes.Add(new DisplayMode
                    {
                        Index = adapter.Modes.Count,
                        Width = w,
                        Height = h,
                        RefreshRate = 0,
                    });
                }
                if (adapter.Modes.Count > 0)
                    result.Add(adapter);
            }
            return result;
        }

        private static string ReadAll(string path)
        {
            try { return File.ReadAllText(path); }
            catch (IOException) { return string.Empty; }
            catch (UnauthorizedAccessException) { return string.Empty; }
        }

        public void Dispose()
        {
            if (_sdl != IntPtr.Zero)
            {
                var quit = Fn<QuitSubSystemFn>("SDL_QuitSubSystem");
                if (quit != null)
                    quit(SDL_INIT_VIDEO);
                NativeLibrary.Free(_sdl);
                _sdl = IntPtr.Zero;
            }
        }
    }
}
