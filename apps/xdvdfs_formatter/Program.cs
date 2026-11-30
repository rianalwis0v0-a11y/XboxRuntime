using System.Diagnostics;\nusing System.Drawing;\nusing System.Windows.Forms;

namespace XboxRuntime.XdvdfsFormatter;

internal static class Program
{
    [STAThread]
    static void Main()
    {
        ApplicationConfiguration.Initialize();
        Application.Run(new FormatterForm());
    }
}

internal sealed class FormatterForm : Form
{
    private readonly TextBox sourceBox = new() { Dock = DockStyle.Fill };
    private readonly TextBox outputBox = new() { Dock = DockStyle.Fill };
    private readonly TextBox logBox = new() { Dock = DockStyle.Fill, Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Vertical };
    private readonly Button buildButton = new() { Text = "Build XDVDFS Image", AutoSize = true };
    private readonly ProgressBar progress = new() { Width = 180, Style = ProgressBarStyle.Marquee, Visible = false };

    public FormatterForm()
    {
        Text = "XboxRuntime XDVDFS Formatter";
        MinimumSize = new Size(720, 460);
        StartPosition = FormStartPosition.CenterScreen;

        var sourceBrowse = new Button { Text = "Browse…", AutoSize = true };
        sourceBrowse.Click += (_, _) => BrowseSource();
        var outputBrowse = new Button { Text = "Save image…", AutoSize = true };
        outputBrowse.Click += (_, _) => BrowseOutput();

        var grid = new TableLayoutPanel { Dock = DockStyle.Top, AutoSize = true, Padding = new Padding(12), ColumnCount = 3, RowCount = 3 };
        grid.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 110));
        grid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        grid.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        grid.Controls.Add(new Label { Text = "Source folder:", AutoSize = true, Anchor = AnchorStyles.Left }, 0, 0);
        grid.Controls.Add(sourceBox, 1, 0);
        grid.Controls.Add(sourceBrowse, 2, 0);
        grid.Controls.Add(new Label { Text = "Output image:", AutoSize = true, Anchor = AnchorStyles.Left }, 0, 1);
        grid.Controls.Add(outputBox, 1, 1);
        grid.Controls.Add(outputBrowse, 2, 1);
        grid.Controls.Add(new Label { Text = "Filesystem:", AutoSize = true, Anchor = AnchorStyles.Left }, 0, 2);
        grid.Controls.Add(new Label { Text = "Xbox XDVDFS (XISO)", AutoSize = true, Anchor = AnchorStyles.Left }, 1, 2);

        var top = new Panel { Dock = DockStyle.Top, Height = 72, Padding = new Padding(12) };
        var disclaimer = new Label
        {
            Text = "Creates an XDVDFS image from a folder. This initial version does not format or burn a physical DVD.",
            Dock = DockStyle.Fill,
            TextAlign = ContentAlignment.MiddleLeft
        };
        top.Controls.Add(disclaimer);

        var bottom = new FlowLayoutPanel { Dock = DockStyle.Bottom, AutoSize = true, Padding = new Padding(12) };
        buildButton.Click += async (_, _) => await BuildImageAsync();
        bottom.Controls.Add(buildButton);
        bottom.Controls.Add(progress);

        logBox.Dock = DockStyle.Fill;
        Controls.Add(logBox);
        Controls.Add(bottom);
        Controls.Add(top);
        Controls.Add(grid);
    }

    private void BrowseSource()
    {
        using var dialog = new FolderBrowserDialog { Description = "Choose the folder to pack into XDVDFS" };
        if (dialog.ShowDialog(this) == DialogResult.OK)
            sourceBox.Text = dialog.SelectedPath;
    }

    private void BrowseOutput()
    {
        using var dialog = new SaveFileDialog
        {
            Title = "Save Xbox XDVDFS image",
            Filter = "Xbox image (*.iso;*.xiso)|*.iso;*.xiso|All files (*.*)|*.*",
            DefaultExt = "iso",
            AddExtension = true
        };
        if (dialog.ShowDialog(this) == DialogResult.OK)
            outputBox.Text = dialog.FileName;
    }

    private async Task BuildImageAsync()
    {
        var source = sourceBox.Text.Trim();
        var output = outputBox.Text.Trim();

        if (!Directory.Exists(source))
        {
            MessageBox.Show(this, "Select an existing source folder first.", "Source required", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            return;
        }
        if (string.IsNullOrWhiteSpace(output))
        {
            MessageBox.Show(this, "Choose an output image file.", "Output required", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            return;
        }

        var sourceFull = Path.GetFullPath(source).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
        var outputFull = Path.GetFullPath(output);
        if (outputFull.StartsWith(sourceFull, StringComparison.OrdinalIgnoreCase))
        {
            MessageBox.Show(this, "The output image must be outside the source folder.", "Unsafe output path", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            return;
        }
        if (File.Exists(outputFull) && MessageBox.Show(this, "Overwrite the existing image?", "Confirm overwrite", MessageBoxButtons.YesNo, MessageBoxIcon.Warning) != DialogResult.Yes)
            return;

        buildButton.Enabled = false;
        progress.Visible = true;
        logBox.Clear();
        AppendLog($"Source: {sourceFull}");
        AppendLog($"Output: {outputFull}");

        try
        {
            var cli = FindCli();
            if (cli is null)
            {
                AppendLog("ERROR: xdvdfs-cli was not found on PATH or beside the application.");
                AppendLog("Install the upstream xdvdfs CLI and retry.");
                return;
            }

            var psi = new ProcessStartInfo
            {
                FileName = cli,
                UseShellExecute = false,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                CreateNoWindow = true
            };
            psi.ArgumentList.Add("pack");
            psi.ArgumentList.Add(sourceFull);
            psi.ArgumentList.Add(outputFull);

            using var process = new Process { StartInfo = psi };
            process.OutputDataReceived += (_, e) => { if (e.Data is not null) BeginInvoke(new Action(() => AppendLog(e.Data))); };
            process.ErrorDataReceived += (_, e) => { if (e.Data is not null) BeginInvoke(() => AppendLog(e.Data)); };
            process.Start();
            process.BeginOutputReadLine();
            process.BeginErrorReadLine();
            await process.WaitForExitAsync();

            if (process.ExitCode == 0 && File.Exists(outputFull))
                AppendLog($"SUCCESS: Image created ({new FileInfo(outputFull).Length:N0} bytes).");
            else
                AppendLog($"FAILED: xdvdfs-cli exit code {process.ExitCode}.");
        }
        catch (Exception ex)
        {
            AppendLog($"ERROR: {ex.Message}");
        }
        finally
        {
            progress.Visible = false;
            buildButton.Enabled = true;
        }
    }

    private string? FindCli()
    {
        var local = Path.Combine(AppContext.BaseDirectory, "xdvdfs-cli.exe");
        if (File.Exists(local)) return local;
        var path = Environment.GetEnvironmentVariable("PATH") ?? "";
        foreach (var dir in path.Split(Path.PathSeparator, StringSplitOptions.RemoveEmptyEntries))
        {
            var candidate = Path.Combine(dir, "xdvdfs-cli.exe");
            if (File.Exists(candidate)) return candidate;
            var noExt = Path.Combine(dir, "xdvdfs-cli");
            if (File.Exists(noExt)) return noExt;
        }
        return null;
    }

    private void AppendLog(string message)
    {
        if (logBox.IsDisposed) return;
        logBox.AppendText(message + Environment.NewLine);
    }
}
