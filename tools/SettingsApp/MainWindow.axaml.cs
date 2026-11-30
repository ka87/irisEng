using System;
using System.Collections.Generic;
using System.Linq;
using Avalonia.Controls;
using Avalonia.Markup.Xaml;
// Screen, which Screens.Primary gives back; the Screens property
// itself is on Window and lives in Avalonia.Controls.
using Avalonia.Platform;

namespace IrisEngSettings
{
    public partial class MainWindow : Window
    {
        /// The fastest refresh rate this will offer, in whole hertz.
        ///
        /// The engine's clock floors a frame at 10 ms, because that is
        /// as fast as a frame ever came, so a faster display runs the
        /// game fast rather than smooth. The engine caps the mode it
        /// takes at the same number -- PLT_C_MAXREFRESH in platform.h
        /// -- and the two agree on the value by it being written in
        /// both; there is nowhere for a program in another language to
        /// read it from.
        private const int MaxRefresh = 60;

        /// The size the engine opens its window at when the file names
        /// none, so it is offered whether or not the screen reports a
        /// mode that size. A window is not a display mode and can be
        /// any size at all; the screen's mode list is only a sensible
        /// menu to pick from.
        private const int DefaultWindowWidth = 640;
        private const int DefaultWindowHeight = 480;

        private readonly ComboBox _renderer;
        private readonly ComboBox _adapter;
        private readonly ComboBox _mode;
        private readonly ComboBox _depth;
        private readonly ComboBox _showAs;
        private readonly TextBlock _modeLabel;
        private readonly TextBlock _depthLabel;
        private readonly Button _modeHelp;
        private readonly Button _depthHelp;
        private readonly Button _mipHelp;
        private readonly CheckBox _mipMapping;
        private readonly TextBlock _status;
        private readonly Button _save;

        private List<RendererChoice> _renderers = new List<RendererChoice>();
        private List<Adapter> _adapters = new List<Adapter>();

        /* The list the resolution box is bound to at this moment.
           Everything that selects a resolution selects out of this one
           and not out of a fresh call: WindowSizes builds its entries
           rather than handing back the screen's, so an item from a
           second call is equal to the bound one without being it, and
           setting SelectedItem to it selects nothing at all. */
        private List<DisplayMode> _offered = new List<DisplayMode>();
        private bool _loading;

        /* What the chosen renderer actually reads. The OpenGL renderer
           takes the screen, the size, the refresh rate and how the
           window is shown, and nothing else, so the two Direct3D
           controls are hidden rather than offering a choice nothing
           will act on. */
        private bool _hasDepth;
        private bool _hasModeIndex;
        private string _backendName = string.Empty;

        /* What the file already held, for the settings this window is
           not showing. They are written back exactly as they were
           rather than cleared: the depth format and mip mapping
           because the OpenGL renderer does not read them and a dual
           boot would otherwise lose the Direct3D side's, and the
           resolution because borderless fullscreen takes the screen's
           own and a number from a box nobody could see would be a
           worse answer than the one already there. */
        private int _keptDepth;
        private int _keptMipMapping;
        private int _keptMode;
        private int _keptWidth;
        private int _keptHeight;
        private int _keptRefresh;

        public MainWindow()
        {
            InitializeComponent();

            _renderer = this.FindControl<ComboBox>("RendererBox");
            _adapter = this.FindControl<ComboBox>("AdapterBox");
            _mode = this.FindControl<ComboBox>("ModeBox");
            _depth = this.FindControl<ComboBox>("DepthBox");
            _showAs = this.FindControl<ComboBox>("ShowBox");
            _modeLabel = this.FindControl<TextBlock>("ModeLabel");
            _depthLabel = this.FindControl<TextBlock>("DepthLabel");
            _modeHelp = this.FindControl<Button>("ModeHelp");
            _depthHelp = this.FindControl<Button>("DepthHelp");
            _mipHelp = this.FindControl<Button>("MipHelp");
            _mipMapping = this.FindControl<CheckBox>("MipMappingBox");
            _status = this.FindControl<TextBlock>("StatusText");
            _save = this.FindControl<Button>("SaveButton");

            this.FindControl<Button>("CloseButton").Click += (s, e) => Close();
            this.FindControl<Button>("DefaultsButton").Click += (s, e) => ApplyDefaults();
            _save.Click += (s, e) => Save();
            _adapter.SelectionChanged += (s, e) => AdapterChanged();
            _renderer.SelectionChanged += (s, e) => RendererChanged();
            _showAs.SelectionChanged += (s, e) => ShowAsChanged();

            /* The renderer the player has already chosen, or the one
               this machine prefers when they have not: the engine's
               own order, which is Direct3D first where there is one. */
            _renderers = RendererChoice.Available();
            RendererChoice chosen = RendererChoice.FromIni(Settings.ReadBackend());
            if (chosen == null || !_renderers.Contains(chosen))
                chosen = _renderers[0];

            _loading = true;
            _renderer.ItemsSource = _renderers;
            _renderer.SelectedItem = chosen;
            /* How the window is shown is the same question for both
               renderers, so it is filled once here and a change of
               renderer leaves it alone. The file's own answer arrives
               with the rest of the settings. */
            _showAs.ItemsSource = ShowAs.All();
            _showAs.SelectedItem = ShowAs.BorderlessFullscreen;
            _loading = false;

            Reload();
        }

        private void InitializeComponent()
        {
            AvaloniaXamlLoader.Load(this);
        }

        private RendererChoice CurrentRenderer
        {
            get { return _renderer.SelectedItem as RendererChoice ?? _renderers[0]; }
        }

        private ShowAs CurrentShowAs
        {
            get { return _showAs.SelectedItem as ShowAs ?? ShowAs.BorderlessFullscreen; }
        }

        private Adapter Current
        {
            get { return _adapter.SelectedItem as Adapter; }
        }

        private void RendererChanged()
        {
            if (_loading) return;
            Reload();
        }

        /// Asks the chosen renderer what the screens are and what each
        /// can do, and then loads the file over the top of it.
        ///
        /// Run again whenever the renderer changes, because the answer
        /// is the renderer's and not the machine's: a mode index means
        /// something to Direct3D and nothing to OpenGL, and a depth
        /// format is Direct3D's idea rather than a property of the
        /// screen.
        private void Reload()
        {
            IDisplayBackend backend;

            /* Whatever a previous renderer's failure disabled. */
            _save.IsEnabled = true;
            _adapter.IsEnabled = true;
            _mode.IsEnabled = true;
            _depth.IsEnabled = true;

            _adapters = new List<Adapter>();
            _hasDepth = false;
            _hasModeIndex = false;
            _backendName = string.Empty;

            try
            {
                backend = CurrentRenderer.MakeBackend();
            }
            catch (Exception ex)
            {
                /* Direct3D picked on a machine that has none is the
                   case this is here for, and it is worth saying rather
                   than letting the window come up empty. */
                ShowDepthControls(false);
                Fail("There is no " + CurrentRenderer.Name + " here: " + ex.Message);
                return;
            }

            using (backend)
            {
                _hasDepth = backend.HasDepthFormats;
                _hasModeIndex = backend.HasModeIndex;
                _backendName = backend.Name;
                ShowDepthControls(_hasDepth);
                Populate(backend);
            }
        }

        private void ShowDepthControls(bool shown)
        {
            _depthLabel.IsVisible = shown;
            _depth.IsVisible = shown;
            _depthHelp.IsVisible = shown;
            _mipMapping.IsVisible = shown;
            _mipHelp.IsVisible = shown;
        }

        private void Populate(IDisplayBackend backend)
        {
            try
            {
                _adapters = backend.EnumerateAdapters();
            }
            catch (Exception ex)
            {
                Fail("Could not ask " + backend.Name + " what the screen can do: "
                     + ex.Message);
                return;
            }

            if (_adapters.Count == 0)
            {
                Fail("No screen reported a display mode. Asked: " + backend.Name + ".");
                return;
            }

            _loading = true;
            _adapter.ItemsSource = _adapters;
            _adapter.SelectedIndex = 0;
            _loading = false;
            AdapterChanged();

            LoadExisting();
        }

        private void Fail(string why)
        {
            _status.Text = why;
            _save.IsEnabled = false;
            _adapter.IsEnabled = false;
            _mode.IsEnabled = false;
            _depth.IsEnabled = false;
            _adapter.ItemsSource = null;
            _mode.ItemsSource = null;
            _depth.ItemsSource = null;
        }

        // ---- what the resolution box holds ------------------------

        /// The modes offered for an exclusive fullscreen mode, which is
        /// not everything the screen reports: nothing above the refresh
        /// cap, since the engine will not take it.
        ///
        /// A rate of nought means the list does not carry one -- the
        /// kernel's does not, and Windows says nought for "whatever the
        /// hardware does" -- and that is not a rate above the cap, so
        /// those stay.
        ///
        /// A screen with nothing at or below the cap keeps its whole
        /// list rather than being left with none: the engine's own cap
        /// does the same, taking the slowest mode there is and saying
        /// so. Better a resolution that can be chosen than an empty box.
        private static List<DisplayMode> FullscreenModes(Adapter a)
        {
            List<DisplayMode> slow = a.Modes.Where(m => m.RefreshRate <= MaxRefresh)
                                            .ToList();
            return slow.Count > 0 ? slow : a.Modes;
        }

        /// The sizes offered for a window, which is a different list:
        /// one entry per size and no refresh rates at all, because a
        /// window is drawn on the desktop's own blank and has no mode
        /// of its own to choose.
        ///
        /// Every size the screen reports, not just the ones at or below
        /// the cap -- the cap is about refresh rates, and a window has
        /// none. The engine's own default size is added if the screen
        /// does not report a mode that size, since a window can be any
        /// size at all and the mode list is only a menu.
        private static List<DisplayMode> WindowSizes(Adapter a)
        {
            var seen = new HashSet<long>();
            var list = new List<DisplayMode>();

            foreach (DisplayMode m in a.Modes)
            {
                if (!seen.Add(((long)m.Width << 20) | (long)m.Height))
                    continue;
                list.Add(new DisplayMode
                {
                    /* The real mode's index, so what gets written is
                       still a position in the renderer's own list. The
                       Direct3D renderer does not look it up when it is
                       presenting into a window, but the setting is one
                       it insists on being there and being a number. */
                    Index = m.Index,
                    Width = m.Width,
                    Height = m.Height,
                    RefreshRate = 0,
                });
            }

            if (!list.Any(m => m.Width == DefaultWindowWidth
                               && m.Height == DefaultWindowHeight))
            {
                list.Add(new DisplayMode
                {
                    Index = 0,
                    Width = DefaultWindowWidth,
                    Height = DefaultWindowHeight,
                    RefreshRate = 0,
                });
            }

            list.Sort((x, y) => x.Width != y.Width
                                ? x.Width - y.Width
                                : x.Height - y.Height);
            return list;
        }

        private List<DisplayMode> Offered(Adapter a)
        {
            return CurrentShowAs == ShowAs.InAWindow
                   ? WindowSizes(a) : FullscreenModes(a);
        }

        private void ShowAsChanged()
        {
            if (_loading) return;
            ApplyShowAs();
        }

        /// What the resolution box is for, and whether there is one.
        ///
        /// Three answers, and the control says which: an exclusive mode
        /// is a resolution and a refresh rate, a window is a size, and
        /// borderless fullscreen is the screen's own and so is not a
        /// question at all.
        private void ApplyShowAs()
        {
            ShowAs show = CurrentShowAs;
            bool choose = show != ShowAs.BorderlessFullscreen;

            _modeLabel.Text = show == ShowAs.InAWindow
                              ? "Windowed resolution" : "Fullscreen resolution";
            _modeLabel.IsVisible = choose;
            _mode.IsVisible = choose;
            _modeHelp.IsVisible = choose;

            if (choose)
                RebuildModes();
            else
                _offered = new List<DisplayMode>();
        }

        /// Fills the resolution box for the way the window is being
        /// shown, keeping the size that was selected where the new list
        /// still has it.
        private void RebuildModes()
        {
            Adapter a = Current;
            if (a == null) return;

            DisplayMode was = _mode.SelectedItem as DisplayMode;

            _offered = Offered(a);
            _mode.ItemsSource = _offered;

            if (was != null)
            {
                DisplayMode same = _offered.FirstOrDefault(
                    m => m.Width == was.Width && m.Height == was.Height);
                if (same != null)
                {
                    _mode.SelectedItem = same;
                    return;
                }
            }
            SelectBestMode();
        }

        private void AdapterChanged()
        {
            if (_loading) return;
            Adapter a = Current;
            if (a == null) return;

            _depth.ItemsSource = a.DepthFormats;
            if (a.DepthFormats.Count > 0)
                _depth.SelectedIndex = 0;

            RebuildModes();
        }

        /// Prefers the size the screen is already running at, then the
        /// largest on offer, and among equal sizes the highest refresh
        /// rate -- which the list has already capped.
        ///
        /// Except for a window, where the engine's own default is the
        /// right answer rather than the largest the screen can manage:
        /// a window that fills the screen is a worse first guess than
        /// the size the game would have opened at by itself.
        private void SelectBestMode()
        {
            List<DisplayMode> offered = _offered;

            if (offered.Count == 0) return;

            if (CurrentShowAs == ShowAs.InAWindow)
            {
                DisplayMode small = offered.FirstOrDefault(
                    m => m.Width == DefaultWindowWidth
                         && m.Height == DefaultWindowHeight);
                _mode.SelectedItem = small ?? offered[0];
                return;
            }

            int deskW = 0, deskH = 0;
            Screen primary = Screens != null ? Screens.Primary : null;
            if (primary != null)
            {
                deskW = primary.Bounds.Width;
                deskH = primary.Bounds.Height;
            }

            List<DisplayMode> pool = offered
                .Where(m => m.Width == deskW && m.Height == deskH).ToList();
            if (pool.Count == 0)
            {
                int widest = offered.Max(m => m.Width);
                pool = offered.Where(m => m.Width == widest).ToList();
            }

            _mode.SelectedItem = pool.OrderByDescending(m => m.RefreshRate).First();
            if (_mode.SelectedItem == null)
                _mode.SelectedIndex = 0;
        }

        // ---- the file --------------------------------------------

        private void LoadExisting()
        {
            int? adapter = Settings.ReadDisplayValue(Settings.VideoAdapter);
            int? mode = Settings.ReadDisplayValue(Settings.Mode);
            int? depth = Settings.ReadDisplayValue(Settings.ZBufferDepth);
            int? mip = Settings.ReadDisplayValue(Settings.MipMapping);
            int? win = Settings.ReadDisplayValue(Settings.Windowed);
            int? borderless = Settings.ReadDisplayValue(Settings.Borderless);
            int? width = Settings.ReadDisplayValue(Settings.Width);
            int? height = Settings.ReadDisplayValue(Settings.Height);
            int? refresh = Settings.ReadDisplayValue(Settings.Refresh);

            _keptDepth = depth ?? 0;
            _keptMipMapping = mip ?? 1;
            _keptMode = mode ?? 0;
            _keptWidth = width ?? DefaultWindowWidth;
            _keptHeight = height ?? DefaultWindowHeight;
            _keptRefresh = refresh ?? 0;

            bool complete = _hasDepth
                ? adapter.HasValue && mode.HasValue && depth.HasValue && mip.HasValue
                : width.HasValue && height.HasValue;

            _loading = true;
            Adapter chosen = _adapters.FirstOrDefault(x => x.Ordinal == (adapter ?? 0))
                             ?? _adapters[0];
            _adapter.SelectedItem = chosen;
            /* The two keys back together, the way the engine puts them:
               windowed first, then which kind of fullscreen, and a
               missing borderless means borderless. Before the
               resolution, because it decides which list that is. */
            _showAs.SelectedItem = ShowAs.FromIni(win, borderless);
            _loading = false;

            AdapterChanged();
            ApplyShowAs();

            /* Direct3D looks the mode up by the index it stored, because
               that index is what its renderer will use. OpenGL has no
               index to trust -- the list is whatever SDL, Windows or
               the kernel reported this time -- so the size is matched
               instead, and the refresh rate chooses between the modes
               that share it.

               Only for a mode there is a box for. Borderless keeps
               what the file had, which is what the kept values above
               are for. */
            if (CurrentShowAs != ShowAs.BorderlessFullscreen)
            {
                List<DisplayMode> offered = _offered;

                if (CurrentShowAs != ShowAs.InAWindow && _hasModeIndex
                    && mode.HasValue)
                {
                    DisplayMode m = offered.FirstOrDefault(x => x.Index == mode.Value);
                    if (m != null) _mode.SelectedItem = m;
                }
                else if (width.HasValue && height.HasValue)
                {
                    List<DisplayMode> sized = offered
                        .Where(x => x.Width == width.Value && x.Height == height.Value)
                        .ToList();
                    DisplayMode m = null;

                    if (refresh.HasValue)
                        m = sized.FirstOrDefault(x => x.RefreshRate == refresh.Value);
                    if (m == null)
                        m = sized.FirstOrDefault();
                    if (m != null) _mode.SelectedItem = m;
                }
            }

            if (_hasDepth && depth.HasValue)
            {
                DepthFormat d = chosen.DepthFormats.FirstOrDefault(
                    x => x.Value == unchecked((uint)depth.Value));
                if (d != null) _depth.SelectedItem = d;
            }

            _mipMapping.IsChecked = mip.HasValue ? mip.Value != 0 : true;

            _status.Text = complete ? "Settings loaded." : "No settings found.";
        }

        private void ApplyDefaults()
        {
            _loading = true;
            _adapter.SelectedItem = _adapters.Count > 0 ? _adapters[0] : null;
            _showAs.SelectedItem = ShowAs.BorderlessFullscreen;
            _loading = false;
            AdapterChanged();
            ApplyShowAs();
            _mipMapping.IsChecked = true;
            _status.Text = "Defaults selected.";
        }

        private void Save()
        {
            Adapter a = Current;
            ShowAs show = CurrentShowAs;
            int mode;
            int width;
            int height;
            int refresh;

            if (a == null)
            {
                _status.Text = "Pick a screen first.";
                return;
            }

            if (show == ShowAs.BorderlessFullscreen)
            {
                /* The screen's own resolution is what the engine takes,
                   and there is no box to read: what the file had goes
                   back in, so switching away from borderless later
                   finds the resolution that was chosen before it. */
                mode = _keptMode;
                width = _keptWidth;
                height = _keptHeight;
                refresh = _keptRefresh;
            }
            else
            {
                DisplayMode m = _mode.SelectedItem as DisplayMode;

                if (m == null)
                {
                    _status.Text = "Pick a resolution first.";
                    return;
                }
                mode = m.Index;
                width = m.Width;
                height = m.Height;
                /* A window has no refresh rate of its own, so none is
                   written. The cap again for a mode: the list is
                   already capped, except on a screen that has nothing
                   at or below it, and what is written must still not
                   ask the engine for more than it takes. */
                refresh = show == ShowAs.InAWindow
                          ? 0
                          : (m.RefreshRate > MaxRefresh ? MaxRefresh : m.RefreshRate);
            }

            uint depthValue;
            bool mip;
            if (_hasDepth)
            {
                DepthFormat d = _depth.SelectedItem as DepthFormat;

                if (d == null)
                {
                    _status.Text = "Pick a depth buffer first.";
                    return;
                }
                depthValue = d.Value;
                mip = _mipMapping.IsChecked == true;
            }
            else
            {
                /* Not this renderer's business, and not this program's
                   to discard: whatever the file already said goes back
                   in unchanged. */
                depthValue = unchecked((uint)_keptDepth);
                mip = _keptMipMapping != 0;
            }

            try
            {
                Settings.Write(a.Ordinal, mode, depthValue, mip, show,
                               width, height, refresh, CurrentRenderer.Key);
            }
            catch (Exception ex)
            {
                _status.Text = "Could not write the settings: " + ex.Message;
                return;
            }

            /* And the kept values are now what was just written, so a
               switch to borderless and a second Save does not put the
               older ones back. */
            _keptMode = mode;
            _keptWidth = width;
            _keptHeight = height;
            _keptRefresh = refresh;
            _keptDepth = unchecked((int)depthValue);
            _keptMipMapping = mip ? 1 : 0;

            _status.Text = "Settings saved.";
        }
    }
}
