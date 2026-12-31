using System.Diagnostics;
using System.IO.Compression;
using System.Net.Http.Headers;
using System.Security.Cryptography;

const string Owner = "baummarder";
const string Repository = "PidginU";
const string AssetName = "PidginU-windows-x86.zip";
string installDir = AppContext.BaseDirectory.TrimEnd(Path.DirectorySeparatorChar);
string tempRoot = Path.Combine(Path.GetTempPath(), "PidginU-Updater-" + Guid.NewGuid().ToString("N"));
string zipPath = Path.Combine(tempRoot, AssetName);
string stageDir = Path.Combine(tempRoot, "stage");

Console.Title = "PidginU Updater";
if (!IsAdministrator())
{
    try
    {
        var elevated = new ProcessStartInfo(Environment.ProcessPath!)
        {
            UseShellExecute = true,
            Verb = "runas",
            WorkingDirectory = AppContext.BaseDirectory
        };
        Process.Start(elevated);
    }
    catch (Exception ex)
    {
        Console.WriteLine("Administratorrechte werden benötigt: " + ex.Message);
        Console.WriteLine("Enter zum Schließen ...");
        Console.ReadLine();
    }
    return;
}
Console.WriteLine("PidginU Updater");
Console.WriteLine("================");
Console.WriteLine("Suche nach dem neuesten GitHub-Release ...");

try
{
    if (!OperatingSystem.IsWindows())
        throw new PlatformNotSupportedException("Dieser Updater ist für Windows vorgesehen.");

    using var http = new HttpClient();
    http.DefaultRequestHeaders.UserAgent.Add(new ProductInfoHeaderValue("PidginU-Updater", "1.0"));
    http.DefaultRequestHeaders.Accept.Add(new MediaTypeWithQualityHeaderValue("application/vnd.github+json"));

    using var releaseResponse = await http.GetAsync($"https://api.github.com/repos/{Owner}/{Repository}/releases/tags/nightly");
    if (releaseResponse.StatusCode == System.Net.HttpStatusCode.NotFound)
        throw new InvalidOperationException("Es gibt noch kein veröffentlichtes GitHub-Release. Bitte später erneut versuchen.");
    releaseResponse.EnsureSuccessStatusCode();

    using var releaseJson = System.Text.Json.JsonDocument.Parse(await releaseResponse.Content.ReadAsStringAsync());
    var assets = releaseJson.RootElement.GetProperty("assets");
    string? downloadUrl = null;
    foreach (var asset in assets.EnumerateArray())
    {
        if (asset.GetProperty("name").GetString() == AssetName)
        {
            downloadUrl = asset.GetProperty("browser_download_url").GetString();
            break;
        }
    }
    if (string.IsNullOrWhiteSpace(downloadUrl))
        throw new InvalidOperationException($"Release-Asset '{AssetName}' fehlt.");

    Directory.CreateDirectory(tempRoot);
    Console.WriteLine("Lade Paket von GitHub herunter ...");
    using (var response = await http.GetAsync(downloadUrl))
    {
        response.EnsureSuccessStatusCode();
        await using var output = File.Create(zipPath);
        await response.Content.CopyToAsync(output);
    }

    Console.WriteLine("Entpacke und prüfe Paket ...");
    Directory.CreateDirectory(stageDir);
    using (var archive = ZipFile.OpenRead(zipPath))
    {
        foreach (var entry in archive.Entries)
        {
            string destination = Path.GetFullPath(Path.Combine(stageDir, entry.FullName));
            string root = Path.GetFullPath(stageDir) + Path.DirectorySeparatorChar;
            if (!destination.StartsWith(root, StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException("Unsicherer ZIP-Pfad im Updatepaket.");
        }
        archive.ExtractToDirectory(stageDir);
    }

    string stagedExe = Path.Combine(stageDir, "pidgin.exe");
    if (!File.Exists(stagedExe))
        throw new InvalidDataException("Das Updatepaket enthält keine pidgin.exe.");

    Console.WriteLine("Beende PidginU, falls es läuft ...");
    foreach (var process in Process.GetProcessesByName("pidgin"))
    {
        try { process.CloseMainWindow(); if (!process.WaitForExit(5000)) process.Kill(true); }
        catch { }
    }

    Console.WriteLine("Installiere Dateien nach " + installDir);
    foreach (string source in Directory.EnumerateFiles(stageDir, "*", SearchOption.AllDirectories))
    {
        string relative = Path.GetRelativePath(stageDir, source);
        if (string.Equals(relative, "Updater.exe", StringComparison.OrdinalIgnoreCase))
            continue; // The running updater cannot replace itself.
        string destination = Path.GetFullPath(Path.Combine(installDir, relative));
        string installRoot = Path.GetFullPath(installDir) + Path.DirectorySeparatorChar;
        if (!destination.StartsWith(installRoot, StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException("Ungültiger Installationspfad.");
        Directory.CreateDirectory(Path.GetDirectoryName(destination)!);
        File.Copy(source, destination, true);
    }

    Console.WriteLine();
    Console.WriteLine("Update erfolgreich abgeschlossen.");
    Console.WriteLine("PidginU kann jetzt wieder gestartet werden.");
}
catch (Exception ex)
{
    Console.WriteLine();
    Console.WriteLine("UPDATE FEHLGESCHLAGEN: " + ex.Message);
    Environment.ExitCode = 1;
}
finally
{
    try { if (Directory.Exists(tempRoot)) Directory.Delete(tempRoot, true); } catch { }
}
Console.WriteLine();
Console.WriteLine("Enter zum Schließen ...");
Console.ReadLine();

static bool IsAdministrator()
{
    try { return new System.Security.Principal.WindowsPrincipal(
        System.Security.Principal.WindowsIdentity.GetCurrent())
        .IsInRole(System.Security.Principal.WindowsBuiltInRole.Administrator); }
    catch { return false; }
}
