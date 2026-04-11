using System.Diagnostics;
using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Threading;
using GoyLoader.Services;

namespace GoyLoader;

public partial class MainWindow : Window
{
    private readonly CancellationTokenSource _lifetimeCts = new();
    private DispatcherTimer? _rlTimer;
    private Process? _rocketLeague;

    public MainWindow()
    {
        InitializeComponent();
        Loaded += OnLoaded;
    }

    private void OnTitleBarMouseLeftButtonDown(object sender, MouseButtonEventArgs e)
    {
        if (e.OriginalSource is DependencyObject d && FindChromeButtonAncestor(d) != null)
            return;
        if (e.LeftButton == MouseButtonState.Pressed)
        {
            try
            {
                DragMove();
            }
            catch
            {
                // Ignore: can throw if the button was released before DragMove runs.
            }
        }
    }

    private static Button? FindChromeButtonAncestor(DependencyObject? child)
    {
        while (child != null)
        {
            if (child is Button b)
                return b;
            child = VisualTreeHelper.GetParent(child);
        }

        return null;
    }

    private void OnChromeMinimizeClick(object sender, RoutedEventArgs e) => WindowState = WindowState.Minimized;

    private void OnChromeCloseClick(object sender, RoutedEventArgs e) => Close();

    private async void OnLoaded(object sender, RoutedEventArgs e)
    {
        Loaded -= OnLoaded;

        BeginWindowEnterAnimation();

        var steam = ProcessFinder.TryGetSteamRocketLeaguePath();
        SteamHint.Text = steam != null
            ? $"Steam: {steam}"
            : "Start game manually if not using Steam.";

        await RunBootstrapAsync();
    }

    private void BeginWindowEnterAnimation()
    {
        var ease = new CubicEase { EasingMode = EasingMode.EaseOut };

        AnimateIn(SubtitleLine, SubtitleTrans, 6, TimeSpan.Zero, TimeSpan.FromMilliseconds(250), ease);
        AnimateIn(StatusCard, StatusCardTrans, 8, TimeSpan.FromMilliseconds(80), TimeSpan.FromMilliseconds(300), ease);
        AnimateIn(RlCard, RlCardTrans, 8, TimeSpan.FromMilliseconds(160), TimeSpan.FromMilliseconds(300), ease);
        AnimateIn(FooterBar, null, 0, TimeSpan.FromMilliseconds(220), TimeSpan.FromMilliseconds(200), ease);
    }

    private static void AnimateIn(UIElement el, TranslateTransform? trans, double slideY,
        TimeSpan delay, TimeSpan duration, IEasingFunction ease)
    {
        var fade = new DoubleAnimation(0, 1, duration)
        {
            EasingFunction = ease,
            BeginTime = delay
        };
        el.BeginAnimation(UIElement.OpacityProperty, fade);

        if (trans != null && slideY > 0)
        {
            var slide = new DoubleAnimation(slideY, 0, duration)
            {
                EasingFunction = ease,
                BeginTime = delay
            };
            trans.BeginAnimation(TranslateTransform.YProperty, slide);
        }
    }

    private void BeginSetupDialogEntranceAnimation()
    {
        SetupDialogScale.ScaleX = 0.94;
        SetupDialogScale.ScaleY = 0.94;
        SetupDialog.BeginAnimation(UIElement.OpacityProperty, null);
        SetupDialog.Opacity = 0;
        var ease = new QuadraticEase { EasingMode = EasingMode.EaseOut };
        var dur = TimeSpan.FromMilliseconds(280);
        SetupDialog.BeginAnimation(UIElement.OpacityProperty,
            new DoubleAnimation(0, 1, dur) { EasingFunction = ease });
        SetupDialogScale.BeginAnimation(ScaleTransform.ScaleXProperty,
            new DoubleAnimation(0.94, 1, dur) { EasingFunction = ease });
        SetupDialogScale.BeginAnimation(ScaleTransform.ScaleYProperty,
            new DoubleAnimation(0.94, 1, dur) { EasingFunction = ease });
    }

    private async Task HideSetupOverlayAnimatedAsync()
    {
        var ease = new QuadraticEase { EasingMode = EasingMode.EaseIn };
        var dur = TimeSpan.FromMilliseconds(220);
        var tcs = new TaskCompletionSource();

        var fade = new DoubleAnimation(1, 0, dur) { EasingFunction = ease };
        fade.Completed += (_, _) => tcs.SetResult();
        SetupOverlay.BeginAnimation(UIElement.OpacityProperty, fade);

        SetupDialogScale.BeginAnimation(ScaleTransform.ScaleXProperty,
            new DoubleAnimation(1, 0.96, dur) { EasingFunction = ease });
        SetupDialogScale.BeginAnimation(ScaleTransform.ScaleYProperty,
            new DoubleAnimation(1, 0.96, dur) { EasingFunction = ease });

        await tcs.Task;
        SetupOverlay.BeginAnimation(UIElement.OpacityProperty, null);
        SetupOverlay.Opacity = 1;
        SetupDialog.BeginAnimation(UIElement.OpacityProperty, null);
        SetupDialog.Opacity = 1;
        SetupDialogScale.ScaleX = 1;
        SetupDialogScale.ScaleY = 1;
    }

    private async Task RunBootstrapAsync()
    {
        SetupOverlay.Visibility = Visibility.Visible;
        SetupOverlay.Opacity = 1;
        BeginSetupDialogEntranceAnimation();
        SetupTitle.Text = "Preparing your system…";
        SetupDetail.Text = "Checking prerequisites…";
        SetupProgress.IsIndeterminate = true;
        SetupBytes.Text = "";

        var status = new Progress<string>(t =>
        {
            Dispatcher.Invoke(() =>
            {
                SetupDetail.Text = t;
                if (t.Contains("silent", StringComparison.OrdinalIgnoreCase) ||
                    t.Contains("Installing ", StringComparison.OrdinalIgnoreCase))
                {
                    SetupProgress.IsIndeterminate = true;
                    SetupBytes.Text = "";
                }

                if (t.StartsWith("Downloading", StringComparison.OrdinalIgnoreCase) ||
                    t.StartsWith("Fetching", StringComparison.OrdinalIgnoreCase))
                {
                    if (t.StartsWith("Fetching", StringComparison.OrdinalIgnoreCase))
                    {
                        SetupProgress.IsIndeterminate = true;
                        SetupBytes.Text = "";
                    }
                    else
                    {
                        SetupProgress.IsIndeterminate = false;
                        SetupProgress.Value = 0;
                    }
                }
            });
        });

        var download = new Progress<DownloadProgress>(p =>
        {
            Dispatcher.Invoke(() =>
            {
                SetupProgress.IsIndeterminate = false;
                if (p.TotalBytes is long total && total > 0)
                {
                    SetupProgress.Value = 100.0 * p.BytesReceived / total;
                    SetupBytes.Text = $"{BytesToMb(p.BytesReceived):F1} / {BytesToMb(total):F1} MB";
                }
                else
                {
                    SetupProgress.IsIndeterminate = true;
                    SetupBytes.Text = $"{BytesToMb(p.BytesReceived):F1} MB";
                }
            });
        });

        try
        {
            await DependencySetupService.EnsurePrerequisitesAsync(status, download, _lifetimeCts.Token);
            SetupTitle.Text = "Ready";
            SetupDetail.Text = "Prerequisites are satisfied.";
            SetupProgress.IsIndeterminate = false;
            SetupProgress.Value = 100;
            SetupBytes.Text = "";
        }
        catch (OperationCanceledException)
        {
            SetupDetail.Text = "Cancelled.";
        }
        catch (Exception ex)
        {
            MessageBox.Show(
                this,
                ex.Message + "\n\nYou can fix issues manually or click \"Retry dependency setup\".",
                "GoyBot Loader — setup",
                MessageBoxButton.OK,
                MessageBoxImage.Warning);
        }
        finally
        {
            await HideSetupOverlayAnimatedAsync();
            Dispatcher.Invoke(() => SetupOverlay.Visibility = Visibility.Collapsed);
        }

        RefreshPrerequisiteLabels();
        StartRocketLeagueTimer();
    }

    private static double BytesToMb(long bytes) => bytes / 1024.0 / 1024.0;

    private void StartRocketLeagueTimer()
    {
        _rlTimer ??= new DispatcherTimer { Interval = TimeSpan.FromSeconds(2) };
        _rlTimer.Tick -= OnRocketLeagueTick;
        _rlTimer.Tick += OnRocketLeagueTick;
        _rlTimer.Start();
        OnRocketLeagueTick(null, EventArgs.Empty);
    }

    private void OnRocketLeagueTick(object? sender, EventArgs e) => PollRocketLeague();

    private void PollRocketLeague()
    {
        try
        {
            try
            {
                _rocketLeague?.Dispose();
            }
            catch
            {
                // ignore
            }

            _rocketLeague = null;
            var found = ProcessFinder.FindRocketLeagueProcesses();
            if (found.Count > 0)
            {
                _rocketLeague = found[0];
                for (var i = 1; i < found.Count; i++)
                {
                    try
                    {
                        found[i].Dispose();
                    }
                    catch
                    {
                        // ignore
                    }
                }
            }

            if (_rocketLeague != null)
            {
                try
                {
                    if (_rocketLeague.HasExited)
                    {
                        try
                        {
                            _rocketLeague.Dispose();
                        }
                        catch
                        {
                            // ignore
                        }

                        _rocketLeague = null;
                    }
                }
                catch
                {
                    try
                    {
                        _rocketLeague?.Dispose();
                    }
                    catch
                    {
                        // ignore
                    }

                    _rocketLeague = null;
                }
            }

            if (_rocketLeague == null)
            {
                RlStatusLine.Text = "RL: Not detected";
                RlStatusLine.Foreground = (Brush)FindResource("BrushImGuiTextMuted")!;
                LogLine.Text = "Launch RL, then inject.";
            }
            else
            {
                RlStatusLine.Text = $"RL: Running (PID {_rocketLeague.Id})";
                RlStatusLine.Foreground = (Brush)FindResource("BrushImGuiGreen")!;
                LogLine.Text = "Ready.";
            }
        }
        catch
        {
            RlStatusLine.Text = "RL: Not detected";
            RlStatusLine.Foreground = (Brush)FindResource("BrushImGuiTextMuted")!;
            _rocketLeague = null;
        }

        UpdateInjectEnabled();
        RefreshStatusIcons();
    }

    private void RefreshStatusIcons()
    {
        var r = DependencyChecker.Evaluate();
        var embedded = PayloadExtractor.IsPayloadEmbedded();

        VcIconOk.Visibility = r.VcRedistX64Ok ? Visibility.Visible : Visibility.Collapsed;
        VcIconErr.Visibility = r.VcRedistX64Ok ? Visibility.Collapsed : Visibility.Visible;

        ViGEmIconOk.Visibility = r.ViGEm == ViGEmBusStatus.Running ? Visibility.Visible : Visibility.Collapsed;
        ViGEmIconWarn.Visibility = (r.ViGEm == ViGEmBusStatus.Stopped || r.ViGEm == ViGEmBusStatus.NotInstalled)
            ? Visibility.Visible
            : Visibility.Collapsed;
        ViGEmIconErr.Visibility = r.ViGEm == ViGEmBusStatus.Unknown ? Visibility.Visible : Visibility.Collapsed;

        NvGpuIconOk.Visibility = r.NvidiaGpu == NvidiaGpuStatus.Present ? Visibility.Visible : Visibility.Collapsed;
        NvGpuIconWarn.Visibility = r.NvidiaGpu == NvidiaGpuStatus.NotFound ? Visibility.Visible : Visibility.Collapsed;
        NvGpuIconErr.Visibility = r.NvidiaGpu == NvidiaGpuStatus.Unknown ? Visibility.Visible : Visibility.Collapsed;

        PayloadIconOk.Visibility = embedded ? Visibility.Visible : Visibility.Collapsed;
        PayloadIconWarn.Visibility = embedded ? Visibility.Collapsed : Visibility.Visible;

        var rlRunning = _rocketLeague != null;
        if (rlRunning)
        {
            try
            {
                rlRunning = !_rocketLeague!.HasExited;
            }
            catch
            {
                rlRunning = false;
            }
        }

        RlIconOk.Visibility = rlRunning ? Visibility.Visible : Visibility.Collapsed;
        RlIconIdle.Visibility = rlRunning ? Visibility.Collapsed : Visibility.Visible;
    }

    private void RefreshPrerequisiteLabels()
    {
        var r = DependencyChecker.Evaluate();

        VcDetail.Text = r.VcRedistDetail;
        VcDetail.Foreground = r.VcRedistX64Ok
            ? (Brush)FindResource("BrushImGuiGreen")!
            : (Brush)FindResource("BrushImGuiAccent")!;

        ViGEmDetail.Text = r.ViGEmDetail;
        ViGEmDetail.Foreground = r.ViGEm switch
        {
            ViGEmBusStatus.Running => (Brush)FindResource("BrushImGuiGreen")!,
            ViGEmBusStatus.Stopped => (Brush)FindResource("BrushImGuiWarn")!,
            ViGEmBusStatus.NotInstalled => (Brush)FindResource("BrushImGuiWarn")!,
            _ => (Brush)FindResource("BrushImGuiAccent")!
        };

        NvidiaGpuDetail.Text = r.NvidiaGpuDetail;
        NvidiaGpuDetail.Foreground = r.NvidiaGpu switch
        {
            NvidiaGpuStatus.Present => (Brush)FindResource("BrushImGuiGreen")!,
            NvidiaGpuStatus.NotFound => (Brush)FindResource("BrushImGuiWarn")!,
            _ => (Brush)FindResource("BrushImGuiAccent")!
        };

        var embedded = PayloadExtractor.IsPayloadEmbedded();
        PayloadStatus.Text = embedded
            ? "Embedded"
            : "Not embedded";
        PayloadStatus.Foreground = embedded
            ? (Brush)FindResource("BrushImGuiGreen")!
            : (Brush)FindResource("BrushImGuiWarn")!;

        UpdateInjectEnabled();
        RefreshStatusIcons();
    }

    private void UpdateInjectEnabled()
    {
        var r = DependencyChecker.Evaluate();
        var embedded = PayloadExtractor.IsPayloadEmbedded();
        // ViGEmBus is optional: bot uses Internal (SDK) input without it; virtual controller requires ViGEm.
        var ok = embedded && r.VcRedistX64Ok && _rocketLeague != null;
        if (_rocketLeague != null)
        {
            try
            {
                ok = ok && !_rocketLeague.HasExited;
            }
            catch
            {
                ok = false;
            }
        }

        BtnInject.IsEnabled = ok;
    }

    private async void OnRetryDepsClick(object sender, RoutedEventArgs e)
    {
        BtnRetryDeps.IsEnabled = false;
        try
        {
            await RunBootstrapAsync();
        }
        finally
        {
            BtnRetryDeps.IsEnabled = true;
        }
    }

    private void OnLaunchRlClick(object sender, RoutedEventArgs e)
    {
        if (ProcessFinder.TryLaunchSteamRocketLeague())
            MessageBox.Show(this, "RL launched — wait for main menu.",
                "ABUSE", MessageBoxButton.OK, MessageBoxImage.Information);
        else
            MessageBox.Show(this, "Could not launch via Steam. Start RL manually.",
                "ABUSE", MessageBoxButton.OK, MessageBoxImage.Warning);
    }

    private async void OnInjectClick(object sender, RoutedEventArgs e)
    {
        if (_rocketLeague == null)
        {
            MessageBox.Show(this, "Rocket League is not running.", "GoyBot Loader", MessageBoxButton.OK, MessageBoxImage.Warning);
            return;
        }

        try
        {
            if (_rocketLeague.HasExited)
            {
                PollRocketLeague();
                MessageBox.Show(this, "That session ended — wait for Rocket League again.", "GoyBot Loader", MessageBoxButton.OK, MessageBoxImage.Warning);
                return;
            }
        }
        catch
        {
            PollRocketLeague();
            return;
        }

        BtnInject.IsEnabled = false;
        try
        {
            if (!PayloadExtractor.IsPayloadEmbedded())
            {
                MessageBox.Show(this,
                    "Bot payload is not embedded in this build. Run scripts/Package-Payload.ps1 after building internal_bot, then rebuild GoyLoader.",
                    "GoyBot Loader",
                    MessageBoxButton.OK,
                    MessageBoxImage.Warning);
                return;
            }

            var status = new Progress<string>(m => Dispatcher.Invoke(() => LogLine.Text = m));
            var download = new Progress<DownloadProgress>(p =>
            {
                Dispatcher.Invoke(() =>
                {
                    if (p.TotalBytes is long total && total > 0)
                        LogLine.Text = $"Downloading… {100.0 * p.BytesReceived / total:F0}%";
                });
            });

            await DependencySetupService.EnsureVcRedistPresentAsync(status, download, _lifetimeCts.Token);
            DependencySetupService.TryStartViGEmIfInstalled(status);
            RefreshPrerequisiteLabels();

            if (!DependencyChecker.Evaluate().VcRedistX64Ok)
            {
                MessageBox.Show(this,
                    "Visual C++ 2015–2022 (x64) is still missing after setup. Reboot if Windows just finished updates, then click \"Retry dependency setup\" or try Inject again.",
                    "GoyBot Loader",
                    MessageBoxButton.OK,
                    MessageBoxImage.Warning);
                return;
            }

            LogLine.Text = "Unpacking bot files…";
            var dir = PayloadExtractor.ExtractPayloadToCache();
            var dll = Path.Combine(dir, "GoySDK.dll");
            LogLine.Text = "Injecting…";
            DllInjector.InjectLoadLibrary(_rocketLeague.Id, dll);
            LogLine.Text = $"Injected (PID {_rocketLeague.Id})";
            MessageBox.Show(this,
                "Injection completed.\n\nUse only where you have permission to do so.",
                "GoyBot Loader", MessageBoxButton.OK, MessageBoxImage.Information);
        }
        catch (OperationCanceledException)
        {
            LogLine.Text = "Cancelled.";
        }
        catch (Exception ex)
        {
            LogLine.Text = ex.Message;
            MessageBox.Show(this, ex.Message, "Injection failed", MessageBoxButton.OK, MessageBoxImage.Error);
        }
        finally
        {
            PollRocketLeague();
        }
    }

    protected override void OnClosed(EventArgs e)
    {
        _lifetimeCts.Cancel();
        _lifetimeCts.Dispose();
        _rlTimer?.Stop();
        _rlTimer = null;
        try
        {
            _rocketLeague?.Dispose();
        }
        catch
        {
            // ignore
        }

        _rocketLeague = null;
        base.OnClosed(e);
    }
}
