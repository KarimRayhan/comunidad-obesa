using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Text;
using System.Windows.Forms;

[assembly: AssemblyTitle("Comunidad Obesa")]
[assembly: AssemblyProduct("Comunidad Obesa")]
[assembly: AssemblyVersion("1.0.0.0")]

internal static class InstaladorComunidad
{
    [STAThread]
    private static int Main(string[] args)
    {
        bool interactivo = args.Length == 0;
        if (!interactivo && (args.Length != 2 || args[0] != "--actualizar"))
            return 2;

        string temporal = Path.Combine(Path.GetTempPath(), "ComunidadObesa-" + Guid.NewGuid().ToString("N"));
        try
        {
            string preferences = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "ComunidadObesa", "launcher-path.txt");
            string existing = interactivo ? FindClient(preferences) : Path.GetFullPath(args[1]);
            if (interactivo && existing != null && File.Exists(Path.Combine(existing, "community_update.py")) &&
                    File.Exists(Path.Combine(existing, "community-update-public.json")))
            {
                OpenLauncher(existing);
                return 0;
            }

            using (Stream payload = Assembly.GetExecutingAssembly().GetManifestResourceStream("comunidad.zip"))
            {
                if (payload == null)
                    throw new InvalidDataException("El instalador está incompleto.");
                using (var archive = new ZipArchive(payload, ZipArchiveMode.Read))
                    archive.ExtractToDirectory(temporal);
            }

            string script = Path.Combine(temporal, "Instalar-Amigos.ps1");
            string result = Path.Combine(temporal, "launcher-path.txt");
            string options = existing == null ? " -Interactivo" : " -SoloActualizar -Destino " + Quote(existing);
            string powershell = Path.Combine(Environment.SystemDirectory, @"WindowsPowerShell\v1.0\powershell.exe");
            var start = new ProcessStartInfo(powershell,
                "-NoProfile -STA -ExecutionPolicy Bypass -File " + Quote(script) + options + " -RutaResultado " + Quote(result));
            start.UseShellExecute = false;
            start.CreateNoWindow = true;
            start.RedirectStandardError = true;
            start.StandardErrorEncoding = Encoding.Default;

            using (Process process = Process.Start(start))
            {
                string errors = process.StandardError.ReadToEnd().Trim();
                process.WaitForExit();
                if (process.ExitCode != 0)
                    throw new InvalidOperationException(errors.Length > 0 ? errors : "La instalación quedó incompleta.");
            }
            if (interactivo && File.Exists(result))
            {
                string destination = File.ReadAllText(result);
                RememberClient(preferences, destination);
                OpenLauncher(destination);
            }
            return 0;
        }
        catch (Exception error)
        {
            if (interactivo)
                MessageBox.Show(error.Message, "Comunidad Obesa", MessageBoxButtons.OK, MessageBoxIcon.Error);
            else
                Console.Error.WriteLine(error.Message);
            return 1;
        }
        finally
        {
            try { Directory.Delete(temporal, true); }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
        }
    }

    private static string FindClient(string preferences)
    {
        string folder = AppDomain.CurrentDomain.BaseDirectory;
        string saved = File.Exists(preferences) ? File.ReadAllText(preferences).Trim() : null;
        foreach (string path in new[] { Path.Combine(folder, "Cliente-Comunidad"), saved,
            Path.Combine(Path.GetDirectoryName(preferences), "Cliente-Comunidad") })
        {
            if (String.IsNullOrWhiteSpace(path) || !Path.IsPathRooted(path) ||
                String.Equals(Path.GetFullPath(Path.Combine(path, "ComunidadObesa-Red.exe")),
                    Assembly.GetExecutingAssembly().Location, StringComparison.OrdinalIgnoreCase) ||
                !File.Exists(Path.Combine(path, "ComunidadObesa-Red.exe")) ||
                !File.Exists(Path.Combine(path, @"moteur\gow3_pc\out\community-runtime\Uncharted.exe")) ||
                !File.Exists(Path.Combine(path, @"moteur\python\python.exe")))
                continue;

            string ini = Path.Combine(path, "u3_lanceur.ini");
            if (!File.Exists(ini))
                continue;
            foreach (string line in File.ReadLines(ini))
                if (line.StartsWith("jeu=", StringComparison.OrdinalIgnoreCase) && line.Length > 4 &&
                    File.Exists(Path.Combine(line.Substring(4).Trim(), "big3-ps4_Shipping.elf")))
                    return path;
        }
        return null;
    }

    private static void RememberClient(string preferences, string path)
    {
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(preferences));
            File.WriteAllText(preferences, path);
        }
        catch (IOException) { }
        catch (UnauthorizedAccessException) { }
    }

    private static void OpenLauncher(string path)
    {
        var start = new ProcessStartInfo(Path.Combine(path, "ComunidadObesa-Red.exe"));
        start.WorkingDirectory = path;
        start.UseShellExecute = false;
        Process.Start(start).Dispose();
    }

    private static string Quote(string path)
    {
        string quoted = path.TrimEnd('\\');
        return "\"" + quoted + new string('\\', (path.Length - quoted.Length) * 2) + "\"";
    }
}
