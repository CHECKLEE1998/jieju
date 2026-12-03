using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Threading.Tasks;
using System.Windows.Forms;

[assembly: AssemblyTitle("截居安装程序")]
[assembly: AssemblyProduct("截居")]

static class WindowsSetup
{
    private const string AppFile = "Jieju.exe";
    private const string Title = "截居安装程序";

    [STAThread]
    private static int Main(string[] args)
    {
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        bool updating = args.Length != 0;
        bool unattended = args.Length == 5 && args[4] == "--no-restart";
        int oldPid = 0;
        string directory;
        if (updating)
        {
            if ((args.Length != 4 && !unattended) || args[0] != "--install-dir"
                || args[2] != "--wait-for-pid" || !int.TryParse(args[3], out oldPid) || oldPid <= 0)
                return 2;
            directory = args[1];
        }
        else
        {
            directory = ChooseDirectory();
            if (directory == null)
                return 1;
        }

        Version previousVersion = null;
        try
        {
            directory = Path.GetFullPath(directory);
            if (unattended)
                Install(directory, oldPid);
            else
                previousVersion = ShowProgress(directory, oldPid);
        }
        catch (Exception error)
        {
            if (!unattended)
                MessageBox.Show(error.Message, Title, MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 3;
        }

        return unattended || RelaunchApp(directory, previousVersion) ? 0 : 4;
    }

    private static bool RelaunchApp(string directory, Version previousVersion)
    {
        var start = new ProcessStartInfo(Path.Combine(directory, AppFile)) {
            WorkingDirectory = directory,
            Arguments = previousVersion == null ? "" : "--updated-from " + previousVersion,
            UseShellExecute = false
        };
        do
        {
            if (TryStartApp(start))
                return true;
        }
        while (MessageBox.Show("安装已完成，截居未能重新打开。可以重试，或从以下位置手动打开。" +
                               Environment.NewLine + Environment.NewLine + start.FileName,
                               Title, MessageBoxButtons.RetryCancel, MessageBoxIcon.Warning) == DialogResult.Retry);
        return false;
    }

    private static bool TryStartApp(ProcessStartInfo start)
    {
        try
        {
            using (var app = Process.Start(start))
                return app != null && (!app.WaitForExit(1500) || app.ExitCode == 0);
        }
        catch (Win32Exception) { return false; }
        catch (InvalidOperationException) { return false; }
    }

    private static string ChooseDirectory()
    {
        using (var dialog = NewDialog("安装截居"))
        {
            var label = new Label { Text = "选择安装位置。覆盖旧版时，请选中原来存放 Jieju.exe 的文件夹。", AutoSize = true };
            var path = new TextBox { Dock = DockStyle.Fill, Text = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs", "Jieju") };
            var browse = new Button { Text = "浏览…", AutoSize = true };
            var install = new Button { Text = "安装", DialogResult = DialogResult.OK, AutoSize = true };
            var cancel = new Button { Text = "取消", DialogResult = DialogResult.Cancel, AutoSize = true };
            var buttons = new FlowLayoutPanel { AutoSize = true, Dock = DockStyle.Fill, FlowDirection = FlowDirection.RightToLeft };
            buttons.Controls.Add(cancel);
            buttons.Controls.Add(install);
            var fields = new TableLayoutPanel { ColumnCount = 2, Dock = DockStyle.Fill, Padding = new Padding(16) };
            fields.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            fields.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            fields.Controls.Add(label, 0, 0);
            fields.SetColumnSpan(label, 2);
            fields.Controls.Add(path, 0, 1);
            fields.Controls.Add(browse, 1, 1);
            fields.Controls.Add(buttons, 0, 2);
            fields.SetColumnSpan(buttons, 2);
            dialog.Controls.Add(fields);
            dialog.AcceptButton = install;
            dialog.CancelButton = cancel;
            browse.Click += delegate
            {
                using (var picker = new FolderBrowserDialog { Description = label.Text, SelectedPath = path.Text })
                    if (picker.ShowDialog(dialog) == DialogResult.OK)
                        path.Text = picker.SelectedPath;
            };
            return dialog.ShowDialog() == DialogResult.OK ? path.Text.Trim() : null;
        }
    }

    private static Form NewDialog(string title)
    {
        return new Form {
            Text = title, StartPosition = FormStartPosition.CenterScreen, FormBorderStyle = FormBorderStyle.FixedDialog,
            MaximizeBox = false, MinimizeBox = false, AutoScaleMode = AutoScaleMode.Dpi, ClientSize = new Size(490, 126)
        };
    }

    private static Version ShowProgress(string directory, int oldPid)
    {
        Exception failure = null;
        Version previousVersion = null;
        bool finished = false;
        using (var dialog = NewDialog(Title))
        {
            dialog.ClientSize = new Size(490, 85);
            dialog.ControlBox = false;
            dialog.Padding = new Padding(16);
            dialog.Controls.Add(new Label { Text = "正在安装截居…", Dock = DockStyle.Top });
            dialog.Controls.Add(new ProgressBar { Style = ProgressBarStyle.Marquee, Dock = DockStyle.Bottom });
            dialog.FormClosing += delegate(object sender, FormClosingEventArgs args)
            {
                if (!finished && args.CloseReason != CloseReason.WindowsShutDown)
                    args.Cancel = true;
            };
            dialog.Shown += async delegate
            {
                try { previousVersion = await Task.Run(() => Install(directory, oldPid)); }
                catch (Exception error) { failure = error; }
                finished = true;
                dialog.Close();
            };
            dialog.ShowDialog();
        }
        if (!finished)
            throw new IOException("安装提前结束，请重新运行安装程序。");
        if (failure != null)
            throw new IOException(failure.Message, failure);
        return previousVersion;
    }

    private static Version Install(string directory, int oldPid)
    {
        if (directory.TrimEnd(Path.DirectorySeparatorChar) == Path.GetPathRoot(directory).TrimEnd(Path.DirectorySeparatorChar))
            throw new IOException("请选择单独的截居文件夹。");
        string executable = Path.Combine(directory, AppFile);
        WaitForApp(executable, oldPid);
        if (Directory.Exists(directory) && !File.Exists(executable) && Directory.EnumerateFileSystemEntries(directory).Any())
            throw new IOException("请选择一个空文件夹，或选择包含 Jieju.exe 的原安装目录。");
        Directory.CreateDirectory(directory);
        RejectRedirectedPath(directory);
        using (new FileStream(Path.Combine(directory, ".jieju-install.lock"), FileMode.CreateNew,
                              FileAccess.Write, FileShare.None, 1, FileOptions.DeleteOnClose))
        {
            string work = Path.Combine(directory, ".jieju-setup-" + Guid.NewGuid().ToString("N"));
            string payload = Path.Combine(work, "payload");
            string backup = Path.Combine(work, "previous");
            bool preserveBackup = false;
            try
            {
                Directory.CreateDirectory(payload);
                using (Stream stream = Assembly.GetExecutingAssembly().GetManifestResourceStream("JiejuPayload"))
                using (var archive = new ZipArchive(stream, ZipArchiveMode.Read))
                    archive.ExtractToDirectory(payload);
                payload = Path.Combine(payload, "Jieju");
                string replacement = Path.Combine(payload, AppFile);
                if (!File.Exists(replacement))
                    throw new IOException("安装包内容不完整，请重新下载安装包。");
                var previousVersion = ReadAppVersion(executable);
                var installedVersion = ReadAppVersion(replacement);
                var files = Directory.GetFiles(payload, "*", SearchOption.AllDirectories)
                    .Select(file => file.Substring(payload.Length + 1))
                    .OrderBy(file => file == AppFile ? 0 : 1)
                    .Select(file => new InstallFile(file, payload, directory, backup))
                    .ToList();
                ReplaceFiles(files, ref preserveBackup);
                RemoveLegacyTranslation(directory);
                return previousVersion != null && installedVersion != null && previousVersion < installedVersion
                    ? previousVersion : null;
            }
            finally
            {
                if (!preserveBackup)
                    TryDeleteDirectory(work);
            }
        }
    }

    private static Version ReadAppVersion(string path)
    {
        if (!File.Exists(path))
            return null;
        var version = FileVersionInfo.GetVersionInfo(path);
        return string.IsNullOrEmpty(version.FileVersion)
            ? null : new Version(version.FileMajorPart, version.FileMinorPart, version.FileBuildPart);
    }

    private static void WaitForApp(string executable, int pid)
    {
        if (pid == 0)
        {
            var runningApps = Process.GetProcessesByName(Path.GetFileNameWithoutExtension(AppFile));
            foreach (var app in runningApps)
                app.Dispose();
            if (runningApps.Length > 0)
                throw new IOException("截居仍在运行。请通过系统托盘退出后重试安装。");
            return;
        }
        Process oldApp;
        try { oldApp = Process.GetProcessById(pid); }
        catch (ArgumentException) { return; }
        using (oldApp)
        {
            try
            {
                if (!string.Equals(oldApp.MainModule.FileName, executable, StringComparison.OrdinalIgnoreCase))
                    return;
                if (!oldApp.WaitForExit(30000))
                    throw new IOException("截居仍在运行。请通过系统托盘退出后重试安装。");
            }
            catch (InvalidOperationException)
            {
                if (!oldApp.HasExited)
                    throw;
            }
        }
    }

    private static void ReplaceFiles(List<InstallFile> files, ref bool preserveBackup)
    {
        try
        {
            // 先移走旧入口，待依赖复制齐全后才放入新入口。
            foreach (var file in files)
            {
                Directory.CreateDirectory(Path.GetDirectoryName(file.Destination));
                RejectRedirectedPath(file.Destination);
                if (File.Exists(file.Destination))
                {
                    Directory.CreateDirectory(Path.GetDirectoryName(file.Backup));
                    File.Move(file.Destination, file.Backup);
                    file.Saved = true;
                }
            }
            foreach (var file in Enumerable.Reverse(files))
            {
                File.Move(file.Source, file.Destination);
                file.Installed = true;
            }
        }
        catch (Exception)
        {
            try
            {
                foreach (var file in files)
                    if (file.Installed)
                        File.Delete(file.Destination);
                foreach (var file in Enumerable.Reverse(files))
                    if (file.Saved)
                        File.Move(file.Backup, file.Destination);
            }
            catch (Exception)
            {
                preserveBackup = true;
                throw new IOException("无法完成还原。旧文件保留在 " + Path.GetDirectoryName(files[0].Backup));
            }
            throw;
        }
    }

    private static void RejectRedirectedPath(string path)
    {
        for (string current = path; !string.IsNullOrEmpty(current); current = Path.GetDirectoryName(current))
            if ((File.Exists(current) || Directory.Exists(current))
                && (File.GetAttributes(current) & FileAttributes.ReparsePoint) != 0)
                throw new IOException("请选择未使用目录链接的安装位置。");
    }

    private static void RemoveLegacyTranslation(string directory)
    {
        string path = Path.Combine(directory, "translation");
        if (Directory.Exists(path) && (File.GetAttributes(path) & FileAttributes.ReparsePoint) == 0
            && File.Exists(Path.Combine(path, "python.exe"))
            && File.Exists(Path.Combine(path, @"models\en-zh\model\model.bin"))
            && File.Exists(Path.Combine(path, @"models\zh-en\model\model.bin")))
            TryDeleteDirectory(path);
    }

    private static void TryDeleteDirectory(string path)
    {
        try { Directory.Delete(path, true); }
        catch (IOException) {}
        catch (UnauthorizedAccessException) {}
    }

    private sealed class InstallFile
    {
        public readonly string Source;
        public readonly string Destination;
        public readonly string Backup;
        public bool Saved;
        public bool Installed;

        public InstallFile(string relative, string payload, string directory, string backup)
        {
            Source = Path.Combine(payload, relative);
            Destination = Path.Combine(directory, relative);
            Backup = Path.Combine(backup, relative);
        }
    }
}
