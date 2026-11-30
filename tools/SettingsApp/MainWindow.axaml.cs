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
        /// The engine's clock floors a frame at 10 ms because that is
        /// as fast as a frame ever came, so a faster display runs the
        /// game fast rather than smooth. The engine caps the mode it
        /// takes at the same number -- PLT_C_MAXREFRESH in platform.h
        /// -- and the two agree on the value by it being written in
        /// both; there is nowhere for a program in another language to
        /// read it from.
        private const int MaxRefresh = 60;

        private readonly ComboBox _renderer;
        private readonly ComboBox _adapter;
        private readonly ComboBox _mode;
        private readonly ComboBox _depth;
        private readonly TextBlock _depthLabel;
        private readonly CheckBox _mipMapping;
        private readonly ComboBox _showAs;
        private readonly TextBlock _status;
        private readonly Button _save;

        private List<RendererChoice> _renderers = new List<RendererChoice>();
        private List<Adapter> _adapters = new List<Adapter>();
        private bool _loading;

        /* What the chosen renderer actually reads. The OpenGL renderer
           takes the screen, the size, the refresh rate and the
           windowed flag and nothing else, so the two Direct3D controls
           are hidden rather than offering a choice nothing will act on
           -- and the values already in the file are written back
           untouched, so changing renderer, or a dual boot, does not
           lose the other one's. */
        private bool _hasDepth;
        private bool _hasModeIndex;
        private string _backendName = string.Empty;
        private string _statusMessage = string.Empty;
        private int _keptDepth;
        private int _keptMipMapping;

        public MainWindow()
        {
            InitializeComponent();

            _renderer = this.FindControl<ComboBox>("RendererBox");
            _adapter = this.FindControl<ComboBox>("AdapterBox");
            _mode = this.FindControl<ComboBox>("ModeBox");
            _depth = this.FindControl<ComboBox>("DepthBox");
            _depthLabel = this.FindControl<TextBlock>("DepthLabel");
            _mipMapping = this.FindControl<CheckBox>("MipMappingBox");
            _showAs = this.FindControl<ComboBox>("ShowBox");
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

        private void RendererChanged()
        {
            if (_loading) return;
            Reload();
        }

        private ShowAs CurrentShowAs
        {
            get { return _showAs.SelectedItem as ShowAs ?? ShowAs.BorderlessFullscreen; }
        }

        private void ShowAsChanged()
        {
            if (_loading) return;
            SayWhatTheModeDoes();
        }

        /// The line at the bottom, which is a message plus what the
        /// chosen resolution does under the chosen way of showing the
        /// window.
        ///
        /// The two are kept apart and rendered together rather than
        /// appended, because the second half changes on its own every
        /// time that combo moves -- appending would pile one sentence
        /// on the last.
        ///
        /// The resolution is written whichever of the three is chosen,
        /// because it means something again as soon as another one is,
        /// but it is not always read: a player who picks borderless
        /// and then a resolution deserves to be told which.
        private void Say(string message)
        {
            _statusMessage = message;
            SayWhatTheModeDoes();
        }

        private void SayWhatTheModeDoes()
        {
            if (!_save.IsEnabled)
            {
                /* A renderer with no list to offer: the reason is the
                   whole of the line, and a note about a resolution
                   nobody can choose would be noise. */
                _status.Text = _statusMessage;
                return;
            }
            _status.Text = _statusMessage + " In "
                           + CurrentShowAs.Name.ToLowerInvariant() + ", "
                           + CurrentShowAs.ModeNote + ".";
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
            _mipMapping.IsVisible = shown;
        }

        private void Populate(IDisplayBackend backend)
        {
            string where = backend.Name;
            try
            {
                _adapters = backend.EnumerateAdapters();
            }
            catch (Exception ex)
            {
                Fail("Could not ask " + where + " what the screen can do: " + ex.Message);
                return;
            }

            if (_adapters.Count == 0)
            {
                Fail("Nothing reported a display mode, so there is nothing to choose "
                     + "between. Asked: " + where + ".");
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
            _statusMessage = why;
            _status.Text = why;
            _save.IsEnabled = false;
            _adapter.IsEnabled = false;
            _mode.IsEnabled = false;
            _depth.IsEnabled = false;
            _adapter.ItemsSource = null;
            _mode.ItemsSource = null;
            _depth.ItemsSource = null;
        }

        private Adapter Current
        {
            get { return _adapter.SelectedItem as Adapter; }
        }

        /// The modes a screen is offered for, which is not everything
        /// it reports: nothing above the refresh cap is offered, since
        /// the engine will not take it.
        ///
        /// A rate of nought means the list does not carry one -- the
        /// kernel's does not, and Windows says nought for "whatever the
        /// hardware does" -- and that is not a rate above the cap, so
        /// those stay.
        ///
        /// A screen with nothing at or below the cap keeps its whole
        /// list rather than being left with none: the engine's own cap
        /// does the same, taking the slowest mode there is and saying
        /// so. Better a resolution that can be chosen than an empty
        /// box.
        private static List<DisplayMode> Offered(Adapter a)
        {
            List<DisplayMode> slow = a.Modes.Where(m => m.RefreshRate <= MaxRefresh)
                                            .ToList();
            return slow.Count > 0 ? slow : a.Modes;
        }

        private void AdapterChanged()
        {
            if (_loading) return;
            Adapter a = Current;
            if (a == null) return;

            _mode.ItemsSource = Offered(a);
            _depth.ItemsSource = a.DepthFormats;

            SelectBestMode(a);
            if (a.DepthFormats.Count > 0)
                _depth.SelectedIndex = 0;
        }

        /// Prefers the size the screen is already running at, then the
        /// largest on offer, and among equal sizes the highest refresh
        /// rate -- which is already capped by Offered above.
        private void SelectBestMode(Adapter a)
        {
            List<DisplayMode> offered = Offered(a);

            if (offered.Count == 0) return;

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

        private void LoadExisting()
        {
            int? adapter = Settings.ReadDisplayValue(Settings.VideoAdapter);
            int? mode = Settings.ReadDisplayValue(Settings.Mode);
            int? depth = Settings.ReadDisplayValue(Settings.ZBufferDepth);
            int? mip = Settings.ReadDisplayValue(Settings.MipMapping);
            int? win = Settings.ReadDisplayValue(Settings.Windowed);
            int? width = Settings.ReadDisplayValue(Settings.Width);
            int? height = Settings.ReadDisplayValue(Settings.Height);
            int? refresh = Settings.ReadDisplayValue(Settings.Refresh);
            int? borderless = Settings.ReadDisplayValue(Settings.Borderless);

            _keptDepth = depth ?? 0;
            _keptMipMapping = mip ?? 1;

            bool complete = _hasDepth
                ? adapter.HasValue && mode.HasValue && depth.HasValue && mip.HasValue
                : width.HasValue && height.HasValue;

            _loading = true;
            Adapter chosen = _adapters.FirstOrDefault(x => x.Ordinal == (adapter ?? 0))
                             ?? _adapters[0];
            _adapter.SelectedItem = chosen;
            _loading = false;
            AdapterChanged();

            /* Direct3D looks the mode up by the index it stored, because
               that index is what its renderer will use. OpenGL has no
               index to trust -- the list is whatever SDL, Windows or
               the kernel reported this time -- so the size is matched
               instead, and the refresh rate chooses between the modes
               that share it. */
            if (_hasModeIndex && mode.HasValue)
            {
                DisplayMode m = Offered(chosen).FirstOrDefault(x => x.Index == mode.Value);
                if (m != null) _mode.SelectedItem = m;
            }
            else if (width.HasValue && height.HasValue)
            {
                List<DisplayMode> sized = Offered(chosen)
                    .Where(x => x.Width == width.Value && x.Height == height.Value)
                    .ToList();
                DisplayMode m = null;

                if (refresh.HasValue)
                    m = sized.FirstOrDefault(x => x.RefreshRate == refresh.Value);
                if (m == null)
                    m = sized.FirstOrDefault();
                if (m != null) _mode.SelectedItem = m;
            }

            if (_hasDepth && depth.HasValue)
            {
                DepthFormat d = chosen.DepthFormats.FirstOrDefault(
                    x => x.Value == unchecked((uint)depth.Value));
                if (d != null) _depth.SelectedItem = d;
            }

            _mipMapping.IsChecked = mip.HasValue ? mip.Value != 0 : true;

            /* The two keys back together, the way the engine puts
               them: windowed first, then which kind of fullscreen,
               and a missing borderless means borderless. */
            _loading = true;
            _showAs.SelectedItem = ShowAs.FromIni(win, borderless);
            _loading = false;

            Say(complete
                ? "Existing settings loaded. Screens and modes come from "
                  + _backendName + "; nothing above " + MaxRefresh + " Hz is offered."
                : "No usable settings found; defaults selected. Press Save to write them.");
        }

        private void ApplyDefaults()
        {
            _loading = true;
            _adapter.SelectedItem = _adapters.Count > 0 ? _adapters[0] : null;
            _loading = false;
            AdapterChanged();
            _mipMapping.IsChecked = true;
            _loading = true;
            _showAs.SelectedItem = ShowAs.BorderlessFullscreen;
            _loading = false;
            Say("Defaults selected. Press Save to write them.");
        }

        private void Save()
        {
            Adapter a = Current;
            DisplayMode m = _mode.SelectedItem as DisplayMode;
            if (a == null || m == null)
            {
                Say("Pick a screen and a resolution first.");
                return;
            }

            uint depthValue;
            bool mip;
            if (_hasDepth)
            {
                DepthFormat d = _depth.SelectedItem as DepthFormat;
                if (d == null)
                {
                    Say("Pick a depth buffer first.");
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

            /* The cap again, in the one place a number leaves this
               program: a list that had nothing at or below it is
               offered whole, and what is written then is still not
               allowed to ask the engine for more than it takes. */
            int refresh = m.RefreshRate > MaxRefresh ? MaxRefresh : m.RefreshRate;

            try
            {
                Settings.Write(a.Ordinal, m.Index, depthValue, mip,
                               CurrentShowAs, m.Width, m.Height,
                               refresh, CurrentRenderer.Key);
            }
            catch (Exception ex)
            {
                Say("Could not write the settings: " + ex.Message);
                return;
            }

            Say("Saved to " + Settings.FilePath + ".");
        }
    }
}
