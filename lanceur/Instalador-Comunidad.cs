using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Text;
using System.Windows.Forms;

[assembly: AssemblyTitle("Instalador de Comunidad Obesa")]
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
            using (Stream payload = Assembly.GetExecutingAssembly().GetManifestResourceStream("comunidad.zip"))
            {
                if (payload == null)
                    throw new InvalidDataException("El instalador está incompleto.");
                using (var archive = new ZipArchive(payload, ZipArchiveMode.Read))
                    archive.ExtractToDirectory(temporal);
            }

            string script = Path.Combine(temporal, "Instalar-Amigos.ps1");
            string options = interactivo ? " -Interactivo" : " -SoloActualizar -Destino " + Quote(Path.GetFullPath(args[1]));
            string powershell = Path.Combine(Environment.SystemDirectory, @"WindowsPowerShell\v1.0\powershell.exe");
            var start = new ProcessStartInfo(powershell,
                "-NoProfile -STA -ExecutionPolicy Bypass -File " + Quote(script) + options);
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
                return 0;
            }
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

    private static string Quote(string path)
    {
        string quoted = path.TrimEnd('\\');
        return "\"" + quoted + new string('\\', (path.Length - quoted.Length) * 2) + "\"";
    }
}
