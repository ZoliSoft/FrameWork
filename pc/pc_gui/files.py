"""The Utilities tab: clipboard, content folders, the file browser and transfers."""
import io
import os
import shlex
import subprocess
import zipfile
from PySide6.QtCore import QProcess, QTimer, QUrl, Qt
from PySide6.QtGui import QDesktopServices
from PySide6.QtWidgets import (QAbstractItemView, QApplication, QDialog, QFileDialog, QHBoxLayout,
                               QInputDialog, QLabel, QLineEdit, QMessageBox, QPushButton, QTreeWidget,
                               QTreeWidgetItem, QVBoxLayout)
from datetime import datetime
from pathlib import Path
from desktop_utilities import DEFAULT_TRANSFER_FOLDER, content_folders, create_directory, delete_entries
from .common import (FRAME_UTILITY_COMMAND, INCIDENT_FILE, MAX_TRANSFER_FILE, PARTIAL_DIR, STREAM_BWLIMIT,
                     TRANSFER_STALL_MS, free_name, pc_timeline, rsync_arguments, streaming_from_this_pc,
                     transfer_progress)
from .widgets import SettingsGroup, setting_row


class FilesMixin:
    """Part of the PC app's Window (framework_gui.py)."""

    def _utilities(self):
        page, layout = self._scroll_page()
        layout.setSpacing(20)
        group = SettingsGroup('Clipboard')
        send = QPushButton('Send to Frame')
        send.setAccessibleName('Send PC clipboard to Frame')
        send.clicked.connect(self.send_clipboard_to_frame)
        receive = QPushButton('Get from Frame')
        receive.setAccessibleName('Send Frame clipboard to PC')
        receive.clicked.connect(self.receive_clipboard_from_frame)
        group.add(setting_row('Text', 'Copies text between this PC and the Frame.', send, receive))
        layout.addWidget(group)
        group = SettingsGroup('Diagnostics')
        pull = QPushButton('Pull Logs')
        pull.setAccessibleName('Pull diagnostic logs')
        pull.clicked.connect(self.pull_diagnostics)
        open_logs = QPushButton('Open Folder')
        open_logs.setAccessibleName('Open Log Folder')
        open_logs.clicked.connect(self.open_log_folder)
        group.add(setting_row('Logs', 'Frame and PC logs, in one zip in the Logs folder.', pull, open_logs))
        layout.addWidget(group)

        files = SettingsGroup('Files', 'Double-click a folder to open it')
        col = QVBoxLayout()
        col.setSpacing(10)
        paths = QHBoxLayout()
        paths.setSpacing(14)
        for side in ('pc', 'frame'):
            pane = QVBoxLayout()
            pane.setSpacing(7)
            pane.addWidget(QLabel('This PC' if side == 'pc' else 'Frame', objectName='filePaneTitle'))
            folder_edit = QLineEdit(self.pc_folder if side == 'pc' else DEFAULT_TRANSFER_FOLDER)
            folder_edit.setPlaceholderText('/home/you/Files' if side == 'pc' else DEFAULT_TRANSFER_FOLDER)
            folder_edit.setAccessibleName(('PC' if side == 'pc' else 'Frame') + ' transfer folder')
            folder_edit.returnPressed.connect(self.go_pc_folder if side == 'pc' else self.save_frame_folder)
            setattr(self, side + '_folder_edit', folder_edit)
            folder_controls = QHBoxLayout()
            up = self._symbol_button('up', 'Up one folder',
                                     lambda _checked=False, target=side: self._file_up(target))
            folder_controls.addWidget(up)
            folder_controls.addWidget(folder_edit, 1)
            if side == 'pc':
                browse = self._symbol_button('search', 'Browse PC folders', self.browse_pc_folder)
                folder_controls.addWidget(browse)
            apply_folder = QPushButton('Go')
            apply_folder.setToolTip('Use this folder for transfers')
            apply_folder.clicked.connect(self.go_pc_folder if side == 'pc' else self.save_frame_folder)
            folder_controls.addWidget(apply_folder)
            pane.addLayout(folder_controls)
            location = QLabel('', objectName='muted')
            location.setWordWrap(False)
            location.setMinimumWidth(0)
            location.setMaximumHeight(38)
            location.hide()
            setattr(self, side + '_file_location', location)
            controls = QHBoxLayout()
            refresh = self._symbol_button('refresh', 'Refresh files',
                                          lambda _checked=False, target=side: self._refresh_files(target))
            create = self._symbol_button('folder_add', 'New folder',
                                         lambda _checked=False, target=side: self._new_file_folder(target))
            remove = self._symbol_button('trash', 'Delete selected files',
                                         lambda _checked=False, target=side: self._delete_file_items(target))
            controls.addWidget(refresh)
            controls.addWidget(create)
            controls.addWidget(remove)
            controls.addWidget(location, 1)
            controls.addStretch(0)
            pane.addLayout(controls)
            listing = QTreeWidget(objectName='fileTree')
            listing.setHeaderLabels(['Name', 'Size', 'Type'])
            listing.setSelectionMode(QTreeWidget.SelectionMode.ExtendedSelection)
            listing.setMinimumHeight(250)
            listing.setColumnWidth(0, 190)
            listing.setColumnWidth(1, 80)
            listing.itemDoubleClicked.connect(lambda item, _column, target=side: self._file_open(target, item))
            setattr(self, side + '_file_tree', listing)
            pane.addWidget(listing)
            paths.addLayout(pane, 1)
            if side == 'pc':
                arrows = QVBoxLayout()
                arrows.setSpacing(10)
                arrows.addStretch()
                to_frame = QPushButton('→', objectName='transferArrow')
                to_frame.setFixedSize(46, 46)
                to_frame.setToolTip('Send selected PC files to the current Frame folder')
                to_frame.setAccessibleName('Send selected files to Frame')
                to_frame.clicked.connect(self._send_selected_to_frame)
                to_pc = QPushButton('←', objectName='transferArrow')
                to_pc.setFixedSize(46, 46)
                to_pc.setToolTip('Send selected Frame files to the current PC folder')
                to_pc.setAccessibleName('Send selected files to PC')
                to_pc.clicked.connect(self._send_selected_to_pc)
                arrows.addWidget(to_frame)
                arrows.addWidget(to_pc)
                arrows.addStretch()
                paths.addLayout(arrows)
        col.addLayout(paths)
        self.transfer_queue = QTreeWidget(objectName='transferQueue')
        self.transfer_queue.setHeaderLabels(['Transfer', 'Destination', 'Status'])
        self.transfer_queue.setMaximumHeight(140)
        self.transfer_queue.setColumnWidth(0, 230)
        self.transfer_queue.setColumnWidth(1, 130)
        self.transfer_queue.setSelectionMode(QAbstractItemView.SelectionMode.ExtendedSelection)
        self.transfer_queue.hide()
        col.addWidget(self.transfer_queue)
        queue_actions = QHBoxLayout()
        self.transfer_buttons = (QPushButton('Cancel'), QPushButton('Resume'), QPushButton('Clear Finished'))
        for button, action, tip in zip(self.transfer_buttons,
                                       (self.cancel_transfers, self.resume_transfers, self.clear_finished_transfers),
                                       ('Stop the selected transfers (or all); what arrived is kept for a resume',
                                        'Continue cancelled or failed transfers from where they stopped',
                                        'Remove finished, cancelled and failed transfers from the list')):
            button.setToolTip(tip)
            button.clicked.connect(action)
            button.hide()
            queue_actions.addWidget(button)
        queue_actions.addStretch()
        col.addLayout(queue_actions)
        files.add_block(col, 1)
        layout.addWidget(files, 1)
        return page

    def send_clipboard_to_frame(self):
        data = QApplication.clipboard().text().encode('utf-8')
        if not data:
            self.message.setText('The PC text clipboard is empty.')
            return
        if len(data) > 256 * 1024:
            self.message.setText('Clipboard text must be 256 KB or less.')
            return
        self.message.setText('Sending clipboard to Frame…')
        self._ssh(FRAME_UTILITY_COMMAND + 'clipboard-set',
                  lambda raw: self.message.setText(raw.decode('utf-8', errors='replace').strip()), data)

    def receive_clipboard_from_frame(self):
        self.message.setText('Reading Frame clipboard…')
        def done(raw):
            if len(raw) > 256 * 1024:
                raise ValueError('Frame clipboard text is too large')
            QApplication.clipboard().setText(raw.decode('utf-8'))
            self.message.setText('Frame clipboard copied to PC.')
        self._ssh(FRAME_UTILITY_COMMAND + 'clipboard-get', done)

    def browse_pc_folder(self):
        dialog = QFileDialog(self, 'Choose PC transfer folder', self.pc_folder)
        dialog.setOption(QFileDialog.Option.DontUseNativeDialog, True)
        dialog.setOption(QFileDialog.Option.ShowDirsOnly, True)
        dialog.setFileMode(QFileDialog.FileMode.Directory)
        dialog.setStyleSheet(self.styleSheet())
        if dialog.exec() == QDialog.DialogCode.Accepted and dialog.selectedFiles():
            self.pc_folder_edit.setText(dialog.selectedFiles()[0])
            self.go_pc_folder()

    def go_pc_folder(self):
        path = Path(self.pc_folder_edit.text().strip()).expanduser()
        root = Path(self.pc_browser_root)
        if not path.is_absolute() or '..' in path.parts or len(str(path)) > 512 or path.is_symlink():
            self.message.setText('Choose an absolute PC folder without .. or a symbolic link.')
            return
        if path.resolve().is_relative_to(root.resolve()):
            if not path.is_dir():
                self.message.setText('PC folder is unavailable.')
                return
            relative = path.relative_to(root)
            self.pc_relative = '' if relative == Path('.') else relative.as_posix()
            self._refresh_pc_files()
            return
        self.save_pc_folder()

    def _pc_content_path(self, kind):
        return Path(self.pc_content_folders[kind]).expanduser()

    def open_log_folder(self):
        folder = self._pc_content_path('logs')
        try:
            folder.mkdir(mode=0o700, parents=True, exist_ok=True)
            if not QDesktopServices.openUrl(QUrl.fromLocalFile(str(folder))):
                raise OSError('No file manager could open the folder')
        except OSError as exc:
            self.message.setText('Could not open log folder: ' + str(exc)[:180])

    def save_content_folders(self):
        pc_root = Path(self.content_folder_edits['pc']['root'].text().strip()).expanduser()
        frame_root = self.content_folder_edits['frame']['root'].text().strip().rstrip('/')
        if (not pc_root.is_absolute() or pc_root == Path('/') or '..' in pc_root.parts or
                len(str(pc_root)) > 480 or pc_root.is_symlink()):
            self.message.setText('Choose an absolute PC root without .. or a symbolic link.')
            return
        if not self._valid_frame_folder(frame_root) or len(frame_root) > 480:
            self.message.setText('Use a Frame root under home, starting with ~/ and without ..')
            return
        pc_folders = content_folders(str(pc_root))
        frame_folders = content_folders(frame_root)
        try:
            for folder in pc_folders.values():
                Path(folder).mkdir(mode=0o700, parents=True, exist_ok=True)
        except OSError as exc:
            self.message.setText('Could not create PC content folders: ' + str(exc)[:180])
            return
        self.message.setText('Updating content folders on the Frame…')
        frame_transfer = frame_folders['transfer']
        pc_transfer = pc_folders['transfer']
        self._pc_folder_pending = pc_transfer
        self._frame_folder_pending = frame_transfer

        def finished(state):
            self.pc_content_root = str(pc_root)
            self.frame_content_root = frame_root
            self.pc_content_folders = pc_folders
            self.frame_content_folders = frame_folders
            self.pc_folder = pc_transfer
            self.frame_config = state['config']
            self._pc_folder_pending = None
            self._frame_folder_pending = None
            self.pc_folder_edit.setText(pc_transfer)
            self.frame_folder_edit.setText(frame_transfer)
            self.pc_browser_root = str(Path(pc_transfer).parent)
            self.pc_relative = Path(pc_transfer).name
            self.frame_relative = ''
            self._save_settings()
            self._refresh_pc_files()
            self._refresh_frame_files()
            self.message.setText('Content folders saved on both devices.')
        def failed(_exc):
            self._pc_folder_pending = None
            self._frame_folder_pending = None
        self._frame_rpc('set_content_folders', {'frame_root': frame_root,
                                                'pc_transfer_folder': pc_transfer}, finished, failed)

    def _update_content_folder_fields(self, side, root):
        folders = content_folders(root.strip())
        for kind, field in self.content_folder_edits[side].items():
            if kind != 'root':
                field.setText(folders[kind])

    def save_pc_folder(self):
        path = Path(self.pc_folder_edit.text().strip()).expanduser()
        if not path.is_absolute() or len(str(path)) > 512 or path.is_symlink():
            self.message.setText('Choose an absolute PC folder without a symbolic link.')
            return
        try:
            path.mkdir(mode=0o700, parents=True, exist_ok=True)
            self.pc_folder = str(path)
            self.pc_content_folders['transfer'] = self.pc_folder
            self.content_folder_edits['pc']['transfer'].setText(self.pc_folder)
            self.pc_browser_root = str(path.parent)
            self.pc_relative = path.name
            self._save_settings()
            self._refresh_pc_files()
            self.message.setText('PC transfer folder saved.')
            self._pc_folder_pending = self.pc_folder
            def synced(state):
                self._pc_folder_pending = None
                self.frame_config = state['config']
                self.message.setText('PC transfer folder saved on both devices.')
            self._frame_rpc('set_pc_transfer_folder', {'path': self.pc_folder},
                            synced, on_error=lambda _exc: setattr(self, '_pc_folder_pending', None))
        except OSError as exc:
            self.message.setText('Could not create PC folder: ' + str(exc))

    def _sync_pc_folder(self, config):
        if self._pc_folder_pending:
            return
        raw = config.get('modules', {}).get('customization', {}).get('pc_transfer_folder')
        if not isinstance(raw, str) or len(raw) > 512 or not (raw.startswith('~/') or raw.startswith('/')):
            return
        path = Path(raw).expanduser()
        if not path.is_absolute() or path.is_symlink() or '..' in path.parts:
            return
        if str(path) != self.pc_folder:
            self.pc_folder = str(path)
            self.pc_content_folders['transfer'] = self.pc_folder
            if not self.content_folder_edits['pc']['transfer'].hasFocus():
                self.content_folder_edits['pc']['transfer'].setText(self.pc_folder)
            self.pc_browser_root = str(path.parent)
            self.pc_relative = path.name
            if not self.pc_folder_edit.hasFocus():
                self.pc_folder_edit.setText(self.pc_folder)
            self._save_settings()
            self._refresh_pc_files()

    def save_frame_folder(self):
        folder = self.frame_folder_edit.text().strip()
        if folder.startswith('/home/steamos/'):
            folder = '~/' + folder.removeprefix('/home/steamos/')
        if not self._valid_frame_folder(folder):
            self.message.setText('Use a Frame folder under home, starting with ~/ and without ..')
            return
        self.frame_folder_edit.setText(folder)
        self._frame_folder_pending = folder
        def done(state):
            self._frame_folder_pending = None
            self.frame_config = state['config']
            self.frame_relative = ''
            self._refresh_frame_files()
            self.message.setText('Frame transfer folder saved.')
        self._frame_rpc('set_transfer_folder', {'path': folder}, done,
                        on_error=lambda _exc: setattr(self, '_frame_folder_pending', None))

    @staticmethod
    def _valid_frame_folder(folder):
        return (isinstance(folder, str) and folder.startswith('~/') and len(folder) <= 512 and
                all(part not in ('', '.', '..') for part in folder[2:].split('/')))

    def _frame_transfer_folder(self):
        conf = (self.frame_config or {}).get('modules', {}).get('customization', {})
        folder = conf.get('transfer_folder', DEFAULT_TRANSFER_FOLDER)
        if not self._valid_frame_folder(folder):
            raise ValueError('Frame transfer folder is invalid')
        return folder

    @staticmethod
    def _file_name_ok(name):
        return (isinstance(name, str) and 0 < len(name) <= 255 and name not in ('.', '..') and
                '/' not in name and '\\' not in name and
                not any(ord(char) < 32 or ord(char) == 127 for char in name))

    def _file_directory(self, side):
        root = Path(self.pc_browser_root)
        relative = self.pc_relative if side == 'pc' else self.frame_relative
        directory = root.joinpath(*relative.split('/')) if relative else root
        if side == 'pc' and (directory.is_symlink() or not directory.resolve().is_relative_to(root.resolve())):
            raise ValueError('PC transfer folder must stay inside its configured root')
        return directory

    def _refresh_files(self, side):
        self._refresh_pc_files() if side == 'pc' else self._refresh_frame_files()

    def _fill_file_tree(self, tree, directories, files):
        tree.clear()
        for directory in directories:
            name = directory.get('name') if isinstance(directory, dict) else None
            if self._file_name_ok(name):
                item = QTreeWidgetItem([name, '—', 'Folder'])
                item.setData(0, Qt.ItemDataRole.UserRole, {'kind': 'directory', 'name': name})
                tree.addTopLevelItem(item)
        for file in files:
            name = file.get('name') if isinstance(file, dict) else None
            size = file.get('size') if isinstance(file, dict) else None
            if self._file_name_ok(name) and isinstance(size, int) and not isinstance(size, bool) and 0 <= size <= MAX_TRANSFER_FILE:
                item = QTreeWidgetItem([name, f'{size / 1048576:.1f} MB' if size >= 1048576 else f'{size:,} B', 'File'])
                item.setData(0, Qt.ItemDataRole.UserRole, {'kind': 'file', 'name': name,
                                                           'path': file.get('path'), 'size': size})
                tree.addTopLevelItem(item)

    def _refresh_pc_files(self):
        try:
            directory = self._file_directory('pc')
            directory.mkdir(mode=0o700, parents=True, exist_ok=True)
            directories, files = [], []
            for path in sorted(directory.iterdir(), key=lambda entry: entry.name.casefold()):
                if len(directories) + len(files) >= 300:
                    break
                if path.is_symlink() or not self._file_name_ok(path.name) or path.name == PARTIAL_DIR:
                    continue
                if path.is_dir():
                    directories.append({'name': path.name})
                elif path.is_file():
                    size = path.stat().st_size
                    if size <= MAX_TRANSFER_FILE:
                        files.append({'name': path.name, 'path': str(path), 'size': size})
            self._fill_file_tree(self.pc_file_tree, directories, files)
            if not self.pc_folder_edit.hasFocus():
                self.pc_folder_edit.setText(str(directory))
            self.pc_file_location.hide()
        except (OSError, ValueError) as exc:
            self.pc_file_tree.clear()
            self.pc_file_location.setText('PC folder unavailable')
            self.pc_file_location.show()
            self.message.setText(str(exc)[:200])

    def _refresh_frame_files(self):
        relative = self.frame_relative
        self.frame_file_location.setText('Loading…')
        self.frame_file_location.show()
        self.frame_file_tree.clear()
        self.frame_listing = None
        def failed(_exc):
            if relative == self.frame_relative:
                self.frame_file_location.setText('Frame folder unavailable')
        self._frame_rpc('list_transfer_files', {'relative': relative}, self._fill_frame_listing, failed)

    def _fill_frame_listing(self, listing):
        if not isinstance(listing, dict) or listing.get('relative') != self.frame_relative:
            return
        self.frame_listing = listing
        self._fill_file_tree(self.frame_file_tree, listing.get('directories', []), listing.get('files', []))
        self.frame_file_location.setText(str(listing.get('folder', '')) +
                                         ('/' + self.frame_relative if self.frame_relative else '') if self.frame_relative else '')
        self.frame_file_location.setVisible(bool(self.frame_relative))

    def _file_open(self, side, item):
        data = item.data(0, Qt.ItemDataRole.UserRole)
        if not isinstance(data, dict) or data.get('kind') != 'directory' or not self._file_name_ok(data.get('name')):
            return
        field = side + '_relative'
        current = getattr(self, field)
        setattr(self, field, current + '/' + data['name'] if current else data['name'])
        self._refresh_files(side)

    def _file_up(self, side):
        field = side + '_relative'
        current = getattr(self, field)
        setattr(self, field, current.rpartition('/')[0])
        self._refresh_files(side)

    def _new_file_folder(self, side):
        name, accepted = QInputDialog.getText(self, 'New folder',
                                               'Folder name on ' + ('this PC' if side == 'pc' else 'the Frame') + ':')
        if not accepted or not name.strip():
            return
        name = name.strip()
        if not self._file_name_ok(name):
            self.message.setText('Use a folder name without slashes or control characters.')
            return
        relative = getattr(self, side + '_relative')
        if side == 'pc':
            try:
                create_directory(Path(self.pc_browser_root), relative, name)
                self._refresh_pc_files()
                self.message.setText('Created PC folder ' + name + '.')
            except (OSError, ValueError) as exc:
                self.message.setText(str(exc)[:200])
        else:
            self._frame_rpc('create_transfer_directory', {'relative': relative, 'name': name},
                            lambda listing: (self._fill_frame_listing(listing),
                                             self.message.setText('Created Frame folder ' + name + '.')))

    def _delete_file_items(self, side):
        entries = [item.data(0, Qt.ItemDataRole.UserRole)
                   for item in getattr(self, side + '_file_tree').selectedItems()]
        names = [item.get('name') for item in entries if isinstance(item, dict)]
        if not names or len(names) > 20 or not all(self._file_name_ok(name) for name in names):
            self.message.setText('Select 1–20 files or folders to delete.')
            return
        device = 'this PC' if side == 'pc' else 'the Frame'
        answer = QMessageBox.question(self, 'Delete selected items?',
                                      f'Delete {len(names)} selected item(s) from {device}? '
                                      'Folders and their contents will be permanently deleted.',
                                      QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No,
                                      QMessageBox.StandardButton.No)
        if answer != QMessageBox.StandardButton.Yes:
            return
        relative = getattr(self, side + '_relative')
        if side == 'pc':
            try:
                delete_entries(Path(self.pc_browser_root), relative, names)
                self._refresh_pc_files()
                self.message.setText(f'Deleted {len(names)} item(s) from this PC.')
            except (OSError, ValueError) as exc:
                self.message.setText(str(exc)[:200])
        else:
            self._frame_rpc('delete_transfer_entries', {'relative': relative, 'names': names},
                            lambda listing: (self._fill_frame_listing(listing),
                                             self.message.setText(f'Deleted {len(names)} item(s) from the Frame.')))

    def _selected_files(self, side):
        items = getattr(self, side + '_file_tree').selectedItems()
        files = [item.data(0, Qt.ItemDataRole.UserRole) for item in items]
        files = [item for item in files if isinstance(item, dict) and item.get('kind') == 'file']
        if not files:
            self.message.setText('Select one or more files to transfer.')
            return []
        if len(files) > 20:
            self.message.setText('Select up to 20 files at a time.')
            return []
        return files

    def _transfer_row(self, name, destination):
        row = QTreeWidgetItem([name, destination, 'Queued'])
        self.transfer_queue.addTopLevelItem(row)
        self.transfer_queue.show()
        return row

    def _collision_choice(self, names, device):
        """What to do with files whose names already exist: 'replace', 'keep' (both) or 'skip'."""
        box = QMessageBox(self)
        box.setWindowTitle('Files already exist')
        shown = ', '.join(names[:5]) + (f' and {len(names) - 5} more' if len(names) > 5 else '')
        box.setText(f'{len(names)} file(s) already exist on {device}: {shown}.')
        replace = box.addButton('Replace', QMessageBox.ButtonRole.DestructiveRole)
        keep = box.addButton('Keep Both', QMessageBox.ButtonRole.AcceptRole)
        skip = box.addButton('Skip', QMessageBox.ButtonRole.RejectRole)
        box.setDefaultButton(keep)
        box.exec()
        clicked = box.clickedButton()
        return 'replace' if clicked is replace else 'skip' if clicked is skip or clicked is None else 'keep'

    def _plan_transfers(self, names, existing, device):
        """[(name, destination name)] after asking about any names already taken; None if all skipped."""
        clashes = [name for name in names if name in existing]
        choice = self._collision_choice(clashes, device) if clashes else 'keep'
        plan, taken = [], set(existing)
        for name in names:
            if name in existing and choice == 'skip':
                continue
            target = name if choice == 'replace' or name not in taken else free_name(name, taken)
            taken.add(target)
            plan.append((name, target))
        return plan

    def _send_selected_to_frame(self):
        files = self._selected_files('pc')
        if not files:
            return
        try:
            folder = self._frame_transfer_folder()
            root = self._file_directory('pc').resolve()
            remote = '/home/steamos/' + folder[2:] + ('/' + self.frame_relative if self.frame_relative else '')
            sources = {}
            for file in files:
                source = Path(file['path'])
                if (source.is_symlink() or not source.is_file() or source.parent.resolve() != root or
                        not 0 <= source.stat().st_size <= MAX_TRANSFER_FILE):
                    raise ValueError('Selected PC file is unavailable')
                sources[source.name] = source
            listing = self.frame_listing or {}
            existing = {item['name'] for item in listing.get('files', [])} | \
                       {item['name'] for item in listing.get('directories', [])}
            for name, target in self._plan_transfers(list(sources), existing, 'the Frame'):
                self._queue_transfer({'label': name, 'side': 'Frame', 'local': str(sources[name]),
                                      'remote': remote + '/' + target})
        except (OSError, ValueError) as exc:
            self.message.setText(str(exc)[:200])

    def _send_selected_to_pc(self):
        files = self._selected_files('frame')
        if not files:
            return
        try:
            folder = self._frame_transfer_folder()
            remote = '/home/steamos/' + folder[2:] + ('/' + self.frame_relative if self.frame_relative else '')
            target = self._file_directory('pc')
            target.mkdir(mode=0o700, parents=True, exist_ok=True)
            paths = {}
            for file in files:
                name = file['name']
                if (not self._file_name_ok(name) or file.get('path') != remote + '/' + name or
                        not isinstance(file.get('size'), int) or not 0 <= file['size'] <= MAX_TRANSFER_FILE):
                    raise ValueError('Frame returned an invalid file path')
                paths[name] = file['path']
            existing = {entry.name for entry in target.iterdir()}
            for name, output in self._plan_transfers(list(paths), existing, 'this PC'):
                self._queue_transfer({'label': name, 'side': 'PC', 'local': str(target / output),
                                      'remote': paths[name]})
        except (OSError, ValueError) as exc:
            self.message.setText(str(exc)[:200])

    # ---- Transfer queue: one file at a time, with progress, cancel/resume and a checksum check ----

    def _queue_transfer(self, job):
        job.update(state='queued', row=self._transfer_row(job['label'], job['side']))
        job['row'].setData(0, Qt.ItemDataRole.UserRole, id(job))
        self.transfer_jobs = getattr(self, 'transfer_jobs', [])
        self.transfer_jobs.append(job)
        self._update_transfer_buttons()
        self._next_transfer()

    def _transfer_status(self, job, text):
        job['row'].setText(2, text)

    def _next_transfer(self):
        jobs = getattr(self, 'transfer_jobs', [])
        if any(job['state'] in ('running', 'cancelling', 'verifying') for job in jobs):
            return
        job = next((job for job in jobs if job['state'] == 'queued'), None)
        if job is None:
            self._update_transfer_buttons()
            return
        remote = self.frame_host + ':' + job['remote']
        source, destination = (job['local'], remote) if job['side'] == 'Frame' else (remote, job['local'])
        limited = streaming_from_this_pc()
        process = QProcess(self)
        job.update(state='running', process=process, output=b'', error=b'')
        process.setProgram('rsync')
        process.setArguments(rsync_arguments(source, destination, STREAM_BWLIMIT if limited else None))
        stall = QTimer(process)
        stall.setSingleShot(True)
        stall.timeout.connect(lambda: (job.update(stalled=True), process.terminate()))

        def output():
            job['output'] = (job['output'] + bytes(process.readAllStandardOutput()))[-4096:]
            progress = transfer_progress(job['output'])
            if progress:
                self._transfer_status(job, f'{progress[0]}% · {progress[1]}' + (' (limited while streaming)'
                                                                               if limited else ''))
            stall.start(TRANSFER_STALL_MS)
        process.readyReadStandardOutput.connect(output)
        process.readyReadStandardError.connect(
            lambda: job.update(error=(job['error'] + bytes(process.readAllStandardError()))[-2048:]))
        process.finished.connect(lambda code, _status: self._transfer_done(job, code))
        process.errorOccurred.connect(lambda _error: self._transfer_done(job, -1)
                                      if process.state() == QProcess.ProcessState.NotRunning else None)
        self._transfer_status(job, 'Starting' + (' (limited while streaming)' if limited else ''))
        self.message.setText('Transferring ' + job['label'] + ' to ' + job['side'] + '…')
        process.start()
        stall.start(TRANSFER_STALL_MS)
        self._update_transfer_buttons()

    def _transfer_done(self, job, code):
        process = job.pop('process', None)
        if process is None:
            return
        process.deleteLater()
        if job['state'] == 'cancelling':
            job['state'] = 'cancelled'
            self._transfer_status(job, 'Cancelled: Resume continues it')
        elif code == 0:
            job['state'] = 'verifying'
            self._transfer_status(job, 'Verifying checksum…')
            self._verify_transfer(job)
            return
        else:
            job['state'] = 'failed'
            reason = 'stalled' if job.pop('stalled', False) else \
                job['error'].decode('utf-8', errors='replace').strip().splitlines()[-1:] or ['failed']
            reason = reason if isinstance(reason, str) else reason[0]
            self._transfer_status(job, 'Failed (' + reason[:80] + '): Resume retries it')
            self.message.setText('Could not transfer ' + job['label'] + ': ' + reason[:200])
        self._update_transfer_buttons()
        self._next_transfer()

    def _verify_transfer(self, job):
        """Both copies' SHA-256, compared; a copy that differs is removed (resume sends it again)."""
        local = QProcess(self)
        local.setProgram('sha256sum')
        local.setArguments(['--', job['local']])

        def local_done(code, _status):
            digest = bytes(local.readAllStandardOutput()).split(b' ', 1)[0].decode('ascii', errors='replace')
            local.deleteLater()
            if code != 0 or len(digest) != 64:
                return self._verified(job, None, 'the PC copy could not be read')
            self._ssh('sha256sum -- ' + shlex.quote(job['remote']),
                      lambda raw: self._verified(job, digest == raw.split(b' ', 1)[0].decode('ascii', errors='replace'),
                                                 'the copies differ'),
                      on_error=lambda exc: self._verified(job, None, 'the Frame copy could not be read'))
        local.finished.connect(local_done)
        local.start()

    def _verified(self, job, same, problem):
        if same:
            job['state'] = 'complete'
            self._transfer_status(job, 'Complete · checksum verified')
            self.message.setText('Sent ' + job['label'] + ' to ' + job['side'] + ' (checksum verified).')
            self._refresh_files('frame' if job['side'] == 'Frame' else 'pc')
        else:
            job['state'] = 'failed'
            self._transfer_status(job, 'Failed: ' + problem + (': Resume sends it again' if same is False else ''))
            self.message.setText('Could not verify ' + job['label'] + ': ' + problem + '.')
            if same is False:
                # The received copy is wrong: remove it so a resume sends it whole.
                if job['side'] == 'PC':
                    Path(job['local']).unlink(missing_ok=True)
                else:
                    self._ssh('rm -f -- ' + shlex.quote(job['remote']), lambda _raw: None)
        self._update_transfer_buttons()
        self._next_transfer()

    def _selected_jobs(self):
        ids = {item.data(0, Qt.ItemDataRole.UserRole) for item in self.transfer_queue.selectedItems()}
        return [job for job in getattr(self, 'transfer_jobs', []) if id(job) in ids]

    def cancel_transfers(self):
        jobs = self._selected_jobs() or [job for job in getattr(self, 'transfer_jobs', [])
                                         if job['state'] in ('running', 'queued')]
        for job in jobs:
            if job['state'] == 'queued':
                job['state'] = 'cancelled'
                self._transfer_status(job, 'Cancelled: Resume starts it')
            elif job['state'] == 'running':
                job['state'] = 'cancelling'
                self._transfer_status(job, 'Cancelling…')
                job['process'].terminate()  # rsync keeps what it has for a resume
        self._update_transfer_buttons()

    def resume_transfers(self):
        jobs = self._selected_jobs() or getattr(self, 'transfer_jobs', [])
        for job in jobs:
            if job['state'] in ('cancelled', 'failed'):
                job['state'] = 'queued'
                self._transfer_status(job, 'Queued')
        self._next_transfer()
        self._update_transfer_buttons()

    def clear_finished_transfers(self):
        keep = []
        for job in getattr(self, 'transfer_jobs', []):
            if job['state'] in ('complete', 'cancelled', 'failed'):
                index = self.transfer_queue.indexOfTopLevelItem(job['row'])
                if index >= 0:
                    self.transfer_queue.takeTopLevelItem(index)
            else:
                keep.append(job)
        self.transfer_jobs = keep
        if not keep:
            self.transfer_queue.hide()
        self._update_transfer_buttons()

    def _update_transfer_buttons(self):
        jobs = getattr(self, 'transfer_jobs', [])
        buttons = getattr(self, 'transfer_buttons', None)
        if not buttons:
            return
        cancel, resume, clear = buttons
        cancel.setEnabled(any(job['state'] in ('running', 'queued') for job in jobs))
        resume.setEnabled(any(job['state'] in ('cancelled', 'failed') for job in jobs))
        clear.setEnabled(any(job['state'] in ('complete', 'cancelled', 'failed') for job in jobs))
        for button in buttons:
            button.setVisible(bool(jobs))

    def pull_diagnostics(self):
        self.message.setText('Collecting Frame diagnostic logs…')
        def done(raw):
            if not zipfile.is_zipfile(io.BytesIO(raw)):
                raise ValueError('Frame returned an invalid diagnostic archive')
            folder = self._pc_content_path('logs')
            folder.mkdir(mode=0o700, parents=True, exist_ok=True)
            target = folder / ('FrameWork_Diagnostics_' + datetime.now().strftime('%Y%m%d_%H%M%S') + '.zip')
            with zipfile.ZipFile(io.BytesIO(raw)) as source, zipfile.ZipFile(target, 'w', zipfile.ZIP_DEFLATED) as out:
                timeline = []
                for name in source.namelist():
                    if name in ('manifest.json', 'framework.service.log', 'framey.service.log', 'steam-console-tail.log') \
                            or INCIDENT_FILE.fullmatch(name):
                        out.writestr('Frame/' + name, source.read(name))
                    if name == 'incidents/timeline.txt':
                        timeline += source.read(name).decode('utf-8', errors='replace').splitlines()
                for unit in ('framework-pc.service', 'framework-pc-gui.service'):
                    result = subprocess.run(['journalctl', '--user', '-u', unit, '-n', '1200', '--no-pager',
                                             '--output=short-iso'], capture_output=True, timeout=10, check=False)
                    out.writestr('PC/' + unit + '.log', result.stdout[-2 * 1024 * 1024:])
                    timeline += pc_timeline(result.stdout.decode('utf-8', errors='replace'))
                if any('  Frame  ' in line for line in timeline):
                    # Frame incidents and the PC's service logs on one clock, for lining them up.
                    out.writestr('timeline.txt', '\n'.join(sorted(line for line in timeline if line.strip())) + '\n')
            os.chmod(target, 0o600)
            self.message.setText('Diagnostic logs saved to ' + str(target))
        self._ssh(FRAME_UTILITY_COMMAND + 'diagnostics', done, timeout=60000)
