using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Globalization;
using System.IO;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json;
using System.Windows;
using System.Windows.Data;
using System.Windows.Threading;

namespace Elka.ApplicationAudioRouter.ProcessLoopbackAlpha.App;

internal static class AudioLimits
{
    public const int DefaultOutputChannels = 8;
    public const int MaxOutputChannels = 512;
}

public partial class MainWindow : Window, INotifyPropertyChanged
{
    private readonly DispatcherTimer _timer;
    private readonly List<ChannelMeter> _allChannelMeters = new();
    private readonly ObservableCollection<ChannelChoice> _monoChannelChoices = new();
    private readonly ObservableCollection<ChannelChoice> _stereoChannelChoices = new();
    private DateTime _nextSourceRefreshUtc = DateTime.MinValue;
    private DateTime _nextStatusRefreshUtc = DateTime.MinValue;
    private bool _refreshingLists;
    private PersistedRouterSettings? _pendingSettings;
    private bool _pendingSettingsApplied;
    private int _outputChannelCount = AudioLimits.DefaultOutputChannels;
    private string _statusText = "Choose an output for this router instance, then add active audio apps into its selected output map.";
    private bool _isRunning;
    private OutputChoice? _selectedOutput;

    public MainWindow()
    {
        InitializeComponent();

        Routes = new ObservableCollection<RouteRow>();
        Sources = new ObservableCollection<SourceChoice>();
        Outputs = new ObservableCollection<OutputChoice>();
        ChannelMeters = new ObservableCollection<ChannelMeter>();

        ApplyOutputChannelCount(AudioLimits.DefaultOutputChannels);

        _timer = new DispatcherTimer(DispatcherPriority.Render) { Interval = TimeSpan.FromMilliseconds(16) };
        _timer.Tick += Timer_Tick;

        DataContext = this;
    }

    public event PropertyChangedEventHandler? PropertyChanged;

    public ObservableCollection<RouteRow> Routes { get; }

    public ObservableCollection<SourceChoice> Sources { get; }

    public ObservableCollection<OutputChoice> Outputs { get; }

    public ObservableCollection<ChannelMeter> ChannelMeters { get; }

    public int OutputChannelCount
    {
        get => _outputChannelCount;
        private set
        {
            if (SetField(ref _outputChannelCount, value))
            {
                OnPropertyChanged(nameof(OutputSummaryText));
            }
        }
    }

    public string OutputSummaryText => $"{OutputChannelCount} channel output map";

    public OutputChoice? SelectedOutput
    {
        get => _selectedOutput;
        set
        {
            if (SetField(ref _selectedOutput, value))
            {
                ApplyOutputChannelCount(value?.ChannelCount ?? AudioLimits.DefaultOutputChannels);
            }
        }
    }

    public string StatusText
    {
        get => _statusText;
        set => SetField(ref _statusText, value);
    }

    public string RunningText => _isRunning ? "RUNNING" : "STOPPED";

    private void Window_Loaded(object sender, RoutedEventArgs e)
    {
        _pendingSettings = SettingsStore.Load();
        RefreshLists();
        _timer.Start();
    }

    private void Window_Closing(object? sender, CancelEventArgs e)
    {
        SaveSettings();
        NativeMethods.ElkaPl_Stop();
    }

    private void Refresh_Click(object sender, RoutedEventArgs e)
    {
        RefreshLists();
    }

    private void Start_Click(object sender, RoutedEventArgs e)
    {
        if (SelectedOutput is null)
        {
            StatusText = "Choose the output endpoint for this router instance first.";
            return;
        }

        var nativeRoutes = new List<NativeRouteSpec>();

        foreach (var row in Routes.Where(static r => r.Enabled))
        {
            if (row.Source is null || row.Source.ProcessId == 0 || !row.Source.IsAvailable || row.Channel is null)
            {
                continue;
            }

            nativeRoutes.Add(new NativeRouteSpec
            {
                Enabled = 1,
                ProcessId = row.Source.ProcessId,
                ChannelStart = row.Channel.ChannelStart,
                ChannelCount = row.Mode == RouteMode.Stereo ? 2 : 1,
                OutputChannelCount = SelectedOutput.ChannelCount,
                DeviceId = SelectedOutput.Id
            });
        }

        if (nativeRoutes.Count == 0)
        {
            StatusText = "No enabled routes have both an active audio source and a channel slot selected.";
            return;
        }

        var message = new StringBuilder(2048);
        var result = NativeMethods.ElkaPl_Start(nativeRoutes.ToArray(), nativeRoutes.Count, message, message.Capacity);
        StatusText = message.ToString();
        _isRunning = result != 0;
        OnPropertyChanged(nameof(RunningText));
    }

    private void Stop_Click(object sender, RoutedEventArgs e)
    {
        NativeMethods.ElkaPl_Stop();
        _isRunning = false;
        OnPropertyChanged(nameof(RunningText));
        StatusText = "Stopped.";
    }

    private void Timer_Tick(object? sender, EventArgs e)
    {
        if (DateTime.UtcNow >= _nextSourceRefreshUtc)
        {
            _nextSourceRefreshUtc = DateTime.UtcNow.AddSeconds(2);
            RefreshLists(updateStatus: false, refreshOutputs: false);
        }

        var meters = new float[Math.Clamp(OutputChannelCount, 1, AudioLimits.MaxOutputChannels)];
        if (NativeMethods.ElkaPl_GetMeters(meters, meters.Length) > 0)
        {
            for (var i = 0; i < _allChannelMeters.Count && i < meters.Length; i++)
            {
                _allChannelMeters[i].Value = Math.Clamp(meters[i], 0, 1);
            }

            UpdateRouteMeters(meters);
        }

        if (DateTime.UtcNow >= _nextStatusRefreshUtc)
        {
            _nextStatusRefreshUtc = DateTime.UtcNow.AddMilliseconds(250);
            var status = new StringBuilder(2048);
            if (NativeMethods.ElkaPl_GetStatus(status, status.Capacity) > 0)
            {
                var text = status.ToString();
                if (!string.IsNullOrWhiteSpace(text) && text != StatusText)
                {
                    StatusText = text;
                }
            }
        }
    }

    private void RefreshLists(bool updateStatus = true, bool refreshOutputs = true)
    {
        if (_refreshingLists)
        {
            return;
        }

        _refreshingLists = true;

        try
        {
            var oldSources = Routes.Select(r => r.Source).ToArray();
            var oldOutputId = SelectedOutput?.Id;

            Sources.Clear();
            Sources.Add(SourceChoice.None);
            foreach (var item in ReadNativeLines(NativeMethods.ElkaPl_ListProcesses))
            {
                var source = SourceChoice.TryParse(item);
                if (source is not null && !Sources.Any(s => s.ProcessId == source.ProcessId && s.Display == source.Display))
                {
                    Sources.Add(source);
                }
            }

            if (refreshOutputs)
            {
                Outputs.Clear();
                foreach (var item in ReadNativeLines(NativeMethods.ElkaPl_ListRenderDevices))
                {
                    var output = OutputChoice.TryParse(item);
                    if (output is not null)
                    {
                        Outputs.Add(output);
                    }
                }

                var preferredOutput = Outputs.FirstOrDefault(static d =>
                    d.Name.Contains("VoiceMeeter", StringComparison.OrdinalIgnoreCase) ||
                    d.Name.Contains("VB-Audio", StringComparison.OrdinalIgnoreCase) ||
                    d.Name.Contains("VB-Matrix", StringComparison.OrdinalIgnoreCase)) ?? Outputs.FirstOrDefault();

                var savedOutputId = !_pendingSettingsApplied ? _pendingSettings?.SelectedOutputId : null;
                SelectedOutput = Outputs.FirstOrDefault(o => o.Id == oldOutputId) ??
                    (string.IsNullOrWhiteSpace(savedOutputId) ? null : Outputs.FirstOrDefault(o => o.Id == savedOutputId)) ??
                    preferredOutput;
            }

            for (var i = 0; i < Routes.Count; i++)
            {
                var previous = oldSources.ElementAtOrDefault(i);
                Routes[i].Source = ResolveSource(previous, Routes[i]);
            }

            ApplyPendingSettingsIfNeeded();
            RefreshVisibleChannelMeters();

            if (updateStatus)
            {
                var activeCount = Sources.Count(static s => s.IsAvailable && s.ProcessId != 0);
                StatusText = $"Loaded {activeCount} active audio sources and {Outputs.Count} render endpoints. This app window feeds one selected {OutputChannelCount}-channel output.";
            }
        }
        finally
        {
            _refreshingLists = false;
        }
    }

    private void ApplyOutputChannelCount(int channelCount)
    {
        var clamped = Math.Clamp(channelCount, 1, AudioLimits.MaxOutputChannels);
        OutputChannelCount = clamped;

        RebuildSharedChannelChoices(clamped);
        EnsureRouteRowCount(clamped);

        foreach (var route in Routes)
        {
            route.SetChannelChoices(_monoChannelChoices, _stereoChannelChoices);
        }

        while (_allChannelMeters.Count < clamped)
        {
            var index = _allChannelMeters.Count;
            _allChannelMeters.Add(new ChannelMeter(index, $"CH {index + 1}"));
        }

        while (_allChannelMeters.Count > clamped)
        {
            _allChannelMeters.RemoveAt(_allChannelMeters.Count - 1);
        }

        RefreshVisibleChannelMeters();
    }

    private void RebuildSharedChannelChoices(int channelCount)
    {
        _monoChannelChoices.Clear();
        for (var i = 0; i < channelCount; i++)
        {
            _monoChannelChoices.Add(new ChannelChoice(i, $"CH {i + 1}"));
        }

        _stereoChannelChoices.Clear();
        for (var i = 0; i + 1 < channelCount; i++)
        {
            _stereoChannelChoices.Add(new ChannelChoice(i, $"CH {i + 1}/{i + 2}"));
        }
    }
    private void EnsureRouteRowCount(int rowCount)
    {
        var desiredCount = Math.Clamp(rowCount, 1, AudioLimits.MaxOutputChannels);

        while (Routes.Count < desiredCount)
        {
            var route = new RouteRow(Routes.Count + 1, _monoChannelChoices, _stereoChannelChoices);
            route.PropertyChanged += Route_PropertyChanged;
            Routes.Add(route);
        }

        while (Routes.Count > desiredCount)
        {
            var route = Routes[^1];
            route.PropertyChanged -= Route_PropertyChanged;
            Routes.RemoveAt(Routes.Count - 1);
        }
    }

    private void Route_PropertyChanged(object? sender, PropertyChangedEventArgs e)
    {
        if (e.PropertyName == nameof(RouteRow.Enabled) ||
            e.PropertyName == nameof(RouteRow.Source) ||
            e.PropertyName == nameof(RouteRow.Mode) ||
            e.PropertyName == nameof(RouteRow.Channel))
        {
            RefreshVisibleChannelMeters();
        }
    }

    private void RefreshVisibleChannelMeters()
    {
        var activeChannels = Routes
            .Where(static route => route.Enabled && route.Source is { ProcessId: > 0, IsAvailable: true } && route.Channel is not null)
            .SelectMany(GetActiveChannelIndexes)
            .Where(index => index >= 0 && index < OutputChannelCount && index < _allChannelMeters.Count)
            .Distinct()
            .OrderBy(static index => index)
            .Select(index => _allChannelMeters[index])
            .ToArray();

        ChannelMeters.Clear();
        foreach (var meter in activeChannels)
        {
            ChannelMeters.Add(meter);
        }
    }

    private static IEnumerable<int> GetActiveChannelIndexes(RouteRow route)
    {
        if (route.Channel is null)
        {
            yield break;
        }

        var count = route.Mode == RouteMode.Stereo ? 2 : 1;
        for (var offset = 0; offset < count; offset++)
        {
            yield return route.Channel.ChannelStart + offset;
        }
    }

    private void UpdateRouteMeters(float[] meters)
    {
        foreach (var route in Routes)
        {
            if (!route.Enabled || route.Source is not { ProcessId: > 0, IsAvailable: true } || route.Channel is null)
            {
                route.Meter = 0;
                continue;
            }

            var value = 0f;
            foreach (var index in GetActiveChannelIndexes(route))
            {
                if (index >= 0 && index < meters.Length)
                {
                    value = Math.Max(value, meters[index]);
                }
            }

            route.Meter = Math.Clamp(value, 0, 1);
        }
    }

    private void ApplyPendingSettingsIfNeeded()
    {
        if (_pendingSettingsApplied || _pendingSettings is null)
        {
            return;
        }

        var settings = _pendingSettings;
        _pendingSettingsApplied = true;

        foreach (var savedRoute in settings.Routes.OrderBy(static r => r.Index))
        {
            if (savedRoute.Index < 0 || savedRoute.Index >= Routes.Count)
            {
                continue;
            }

            var row = Routes[savedRoute.Index];
            row.Mode = Enum.TryParse<RouteMode>(savedRoute.Mode, ignoreCase: true, out var mode) ? mode : RouteMode.Stereo;
            row.Channel = row.ChannelChoices.FirstOrDefault(c => c.ChannelStart == savedRoute.ChannelStart) ?? row.ChannelChoices.FirstOrDefault();
            row.Source = ResolvePersistedSource(savedRoute);
            row.Enabled = savedRoute.Enabled && row.Source is { IsAvailable: true, ProcessId: > 0 };
        }
    }

    private SourceChoice ResolvePersistedSource(PersistedRouteSettings savedRoute)
    {
        if (savedRoute.SourceProcessId == 0 && string.IsNullOrWhiteSpace(savedRoute.SourceProcessName))
        {
            return SourceChoice.None;
        }

        var samePid = Sources.FirstOrDefault(s => s.IsAvailable && savedRoute.SourceProcessId != 0 && s.ProcessId == savedRoute.SourceProcessId);
        if (samePid is not null)
        {
            return samePid;
        }

        var sameName = Sources
            .Where(s => s.IsAvailable && !string.IsNullOrWhiteSpace(savedRoute.SourceProcessName) && s.ProcessName.Equals(savedRoute.SourceProcessName, StringComparison.OrdinalIgnoreCase))
            .Take(2)
            .ToArray();
        if (sameName.Length == 1)
        {
            return sameName[0];
        }

        var display = string.IsNullOrWhiteSpace(savedRoute.SourceDisplay)
            ? $"{savedRoute.SourceProcessName} (PID {savedRoute.SourceProcessId})"
            : savedRoute.SourceDisplay;
        display = display.Replace(" [inactive]", string.Empty, StringComparison.OrdinalIgnoreCase);
        var inactive = new SourceChoice(savedRoute.SourceProcessId, savedRoute.SourceProcessName ?? string.Empty, $"{display} [inactive]", false);

        var existing = Sources.FirstOrDefault(s => !s.IsAvailable && s.ProcessId == inactive.ProcessId && s.ProcessName.Equals(inactive.ProcessName, StringComparison.OrdinalIgnoreCase));
        if (existing is not null)
        {
            return existing;
        }

        Sources.Add(inactive);
        return inactive;
    }

    private void SaveSettings()
    {
        SettingsStore.Save(CaptureSettings());
    }

    private PersistedRouterSettings CaptureSettings()
    {
        var settings = new PersistedRouterSettings
        {
            SelectedOutputId = SelectedOutput?.Id,
            SelectedOutputName = SelectedOutput?.Name,
            SelectedOutputBackend = SelectedOutput?.Backend
        };

        for (var i = 0; i < Routes.Count; i++)
        {
            var row = Routes[i];
            if (!ShouldPersistRoute(row))
            {
                continue;
            }

            settings.Routes.Add(new PersistedRouteSettings
            {
                Index = i,
                Enabled = row.Enabled,
                Mode = row.Mode.ToString(),
                ChannelStart = row.Channel?.ChannelStart ?? 0,
                SourceProcessId = row.Source?.ProcessId ?? 0,
                SourceProcessName = row.Source?.ProcessName ?? string.Empty,
                SourceDisplay = row.Source?.Display ?? string.Empty
            });
        }

        return settings;
    }

    private static bool ShouldPersistRoute(RouteRow row)
    {
        return row.Enabled ||
            row.Source is { ProcessId: > 0 } ||
            row.Mode != RouteMode.Stereo ||
            (row.Channel?.ChannelStart ?? 0) != 0;
    }
    private SourceChoice ResolveSource(SourceChoice? previous, RouteRow row)
    {
        if (previous is null || previous.ProcessId == 0)
        {
            return SourceChoice.None;
        }

        var samePid = Sources.FirstOrDefault(s => s.IsAvailable && s.ProcessId == previous.ProcessId);
        if (samePid is not null)
        {
            return samePid;
        }

        var sameName = Sources
            .Where(s => s.IsAvailable && previous.ProcessName.Length > 0 && s.ProcessName.Equals(previous.ProcessName, StringComparison.OrdinalIgnoreCase))
            .Take(2)
            .ToArray();
        if (sameName.Length == 1)
        {
            row.Enabled = false;
            return sameName[0];
        }

        row.Enabled = false;
        var inactive = previous.AsInactive();
        var existing = Sources.FirstOrDefault(s => !s.IsAvailable && s.ProcessId == inactive.ProcessId && s.ProcessName.Equals(inactive.ProcessName, StringComparison.OrdinalIgnoreCase));
        if (existing is not null)
        {
            return existing;
        }

        Sources.Add(inactive);
        return inactive;
    }

    private static IEnumerable<string> ReadNativeLines(Func<StringBuilder, int, int> nativeList)
    {
        var buffer = new StringBuilder(131072);
        _ = nativeList(buffer, buffer.Capacity);
        return buffer.ToString()
            .Split(new[] { '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries)
            .Select(static line => line.Trim())
            .Where(static line => line.Length > 0);
    }

    private bool SetField<T>(ref T field, T value, [CallerMemberName] string? propertyName = null)
    {
        if (EqualityComparer<T>.Default.Equals(field, value))
        {
            return false;
        }

        field = value;
        OnPropertyChanged(propertyName);
        return true;
    }

    private void OnPropertyChanged([CallerMemberName] string? propertyName = null)
    {
        PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
    }
}

public sealed class RouteRow : INotifyPropertyChanged
{
    private bool _enabled;
    private SourceChoice? _source;
    private RouteMode _mode = RouteMode.Stereo;
    private ChannelChoice? _channel;
    private double _meter;
    private ObservableCollection<ChannelChoice> _monoChannelChoices;
    private ObservableCollection<ChannelChoice> _stereoChannelChoices;

    public RouteRow(int index, ObservableCollection<ChannelChoice> monoChannelChoices, ObservableCollection<ChannelChoice> stereoChannelChoices)
    {
        Index = index;
        _monoChannelChoices = monoChannelChoices;
        _stereoChannelChoices = stereoChannelChoices;
        Modes = new[] { RouteMode.Stereo, RouteMode.Mono };
        EnsureModeAvailable();
        EnsureChannelSelection(0);
    }

    public event PropertyChangedEventHandler? PropertyChanged;

    public int Index { get; }

    public RouteMode[] Modes { get; }

    public ObservableCollection<ChannelChoice> ChannelChoices => Mode == RouteMode.Mono ? _monoChannelChoices : _stereoChannelChoices;

    public bool Enabled
    {
        get => _enabled;
        set => SetField(ref _enabled, value);
    }

    public SourceChoice? Source
    {
        get => _source;
        set => SetField(ref _source, value);
    }

    public RouteMode Mode
    {
        get => _mode;
        set
        {
            if (SetField(ref _mode, value))
            {
                EnsureModeAvailable();
                OnPropertyChanged(nameof(ChannelChoices));
                EnsureChannelSelection(Channel?.ChannelStart ?? 0);
            }
        }
    }

    public ChannelChoice? Channel
    {
        get => _channel;
        set => SetField(ref _channel, value);
    }

    public double Meter
    {
        get => _meter;
        set => SetField(ref _meter, value);
    }

    public void SetChannelChoices(ObservableCollection<ChannelChoice> monoChannelChoices, ObservableCollection<ChannelChoice> stereoChannelChoices)
    {
        var previousStart = Channel?.ChannelStart ?? 0;
        _monoChannelChoices = monoChannelChoices;
        _stereoChannelChoices = stereoChannelChoices;
        EnsureModeAvailable();
        OnPropertyChanged(nameof(ChannelChoices));
        EnsureChannelSelection(previousStart);
    }

    private void EnsureModeAvailable()
    {
        if (_mode == RouteMode.Stereo && _stereoChannelChoices.Count == 0)
        {
            _mode = RouteMode.Mono;
            OnPropertyChanged(nameof(Mode));
        }
    }

    private void EnsureChannelSelection(int previousStart)
    {
        Channel = ChannelChoices.FirstOrDefault(c => c.ChannelStart == previousStart) ?? ChannelChoices.FirstOrDefault();
    }

    private bool SetField<T>(ref T field, T value, [CallerMemberName] string? propertyName = null)
    {
        if (EqualityComparer<T>.Default.Equals(field, value))
        {
            return false;
        }

        field = value;
        OnPropertyChanged(propertyName);
        return true;
    }

    private void OnPropertyChanged([CallerMemberName] string? propertyName = null)
    {
        PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
    }
}

public enum RouteMode
{
    Mono,
    Stereo
}

public sealed record SourceChoice(uint ProcessId, string ProcessName, string Display, bool IsAvailable)
{
    public static SourceChoice None { get; } = new(0, string.Empty, "Select active audio app...", true);

    public static SourceChoice? TryParse(string line)
    {
        var parts = line.Split('\t');
        if (parts.Length < 2 || !uint.TryParse(parts[0], NumberStyles.Integer, CultureInfo.InvariantCulture, out var pid) || pid == 0)
        {
            return null;
        }

        var processName = parts[1].Trim();
        var endpointName = parts.Length > 2 ? parts[2].Trim() : string.Empty;
        var sessionName = parts.Length > 3 ? parts[3].Trim() : string.Empty;

        var displayName = processName.Length > 0 ? processName : $"PID {pid}";
        if (sessionName.Length > 0)
        {
            displayName = $"{sessionName} - {displayName}";
        }

        displayName = $"{displayName} (PID {pid})";
        if (endpointName.Length > 0)
        {
            displayName = $"{displayName} - {endpointName}";
        }

        return new SourceChoice(pid, processName, displayName, true);
    }

    public SourceChoice AsInactive()
    {
        var display = Display.Replace(" [inactive]", string.Empty, StringComparison.OrdinalIgnoreCase);
        return this with
        {
            Display = $"{display} [inactive]",
            IsAvailable = false
        };
    }
}

public sealed record OutputChoice(string Backend, string Id, int ChannelCount, string Name)
{
    public string Display => $"{Backend} - {Name} ({ChannelCount} ch)";

    public static OutputChoice? TryParse(string line)
    {
        var parts = line.Split('\t');
        if (parts.Length >= 4 && int.TryParse(parts[2], NumberStyles.Integer, CultureInfo.InvariantCulture, out var channels))
        {
            return new OutputChoice(parts[0].Trim(), parts[1].Trim(), Math.Clamp(channels, 1, AudioLimits.MaxOutputChannels), parts[3].Trim());
        }

        if (parts.Length >= 2)
        {
            return new OutputChoice("WASAPI", parts[0].Trim(), AudioLimits.DefaultOutputChannels, parts[1].Trim());
        }

        return null;
    }
}

public sealed record ChannelChoice(int ChannelStart, string Display);

public sealed class ChannelMeter : INotifyPropertyChanged
{
    private double _value;

    public ChannelMeter(int channelIndex, string label)
    {
        ChannelIndex = channelIndex;
        Label = label;
    }

    public event PropertyChangedEventHandler? PropertyChanged;

    public int ChannelIndex { get; }

    public string Label { get; }

    public double Value
    {
        get => _value;
        set
        {
            if (Math.Abs(_value - value) < 0.0001)
            {
                return;
            }

            _value = value;
            PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(Value)));
        }
    }
}

public sealed class PercentConverter : IValueConverter
{
    public object Convert(object value, Type targetType, object parameter, CultureInfo culture)
    {
        return value is double number ? $"{number * 100:0}%" : "0%";
    }

    public object ConvertBack(object value, Type targetType, object parameter, CultureInfo culture)
    {
        throw new NotSupportedException();
    }
}

[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
internal struct NativeRouteSpec
{
    public int Enabled;
    public uint ProcessId;
    public int ChannelStart;
    public int ChannelCount;
    public int OutputChannelCount;

    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)]
    public string DeviceId;
}

internal sealed class PersistedRouterSettings
{
    public int Version { get; set; } = 1;

    public string? SelectedOutputId { get; set; }

    public string? SelectedOutputName { get; set; }

    public string? SelectedOutputBackend { get; set; }

    public List<PersistedRouteSettings> Routes { get; set; } = new();
}

internal sealed class PersistedRouteSettings
{
    public int Index { get; set; }

    public bool Enabled { get; set; }

    public string Mode { get; set; } = nameof(RouteMode.Stereo);

    public int ChannelStart { get; set; }

    public uint SourceProcessId { get; set; }

    public string SourceProcessName { get; set; } = string.Empty;

    public string SourceDisplay { get; set; } = string.Empty;
}

internal static class SettingsStore
{
    private static readonly JsonSerializerOptions JsonOptions = new() { WriteIndented = true };

    private static string SettingsPath
    {
        get
        {
            var folder = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "ElkaSoft", "ProcessLoopbackRouterAlpha");
            return Path.Combine(folder, "settings.json");
        }
    }

    public static PersistedRouterSettings? Load()
    {
        try
        {
            var path = SettingsPath;
            if (!File.Exists(path))
            {
                return null;
            }

            return JsonSerializer.Deserialize<PersistedRouterSettings>(File.ReadAllText(path), JsonOptions);
        }
        catch
        {
            return null;
        }
    }

    public static void Save(PersistedRouterSettings settings)
    {
        try
        {
            var path = SettingsPath;
            var folder = Path.GetDirectoryName(path);
            if (!string.IsNullOrWhiteSpace(folder))
            {
                Directory.CreateDirectory(folder);
            }

            File.WriteAllText(path, JsonSerializer.Serialize(settings, JsonOptions));
        }
        catch
        {
            // Persistence should never prevent the audio app from closing cleanly.
        }
    }
}
internal static partial class NativeMethods
{
    private const string DllName = "Elka.ApplicationAudioRouter.ProcessLoopbackAlpha.Engine.dll";

    [DllImport(DllName, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Unicode)]
    public static extern int ElkaPl_ListProcesses(StringBuilder buffer, int bufferChars);

    [DllImport(DllName, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Unicode)]
    public static extern int ElkaPl_ListRenderDevices(StringBuilder buffer, int bufferChars);

    [DllImport(DllName, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Unicode)]
    public static extern int ElkaPl_Start([In] NativeRouteSpec[] routes, int routeCount, StringBuilder message, int messageChars);

    [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
    public static extern void ElkaPl_Stop();

    [DllImport(DllName, CallingConvention = CallingConvention.Cdecl)]
    public static extern int ElkaPl_GetMeters([Out] float[] meters, int meterCount);

    [DllImport(DllName, CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Unicode)]
    public static extern int ElkaPl_GetStatus(StringBuilder buffer, int bufferChars);
}










