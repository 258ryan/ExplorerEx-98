# Writes stand-in resources with the numbers the 98 appearance code asks for, so the
# build machine can run that code without any Microsoft files. All art is generated.
import os, struct, sys

def bmp(path, width, height, pixel):
    row = (width * 3 + 3) & ~3
    data = bytearray(row * height)
    for y in range(height):
        for x in range(width):
            r, g, b = pixel(x, y)
            o = (height - 1 - y) * row + x * 3
            data[o:o + 3] = bytes((b, g, r))
    with open(path, 'wb') as f:
        f.write(b'BM' + struct.pack('<IHHI', 54 + len(data), 0, 0, 54))
        f.write(struct.pack('<IiiHHIIiiII', 40, width, height, 1, 24, 0, len(data), 0, 0, 0, 0))
        f.write(data)

def strip(hot):
    def pixel(x, y):
        index, cx = divmod(x, 20)
        if 3 <= cx < 17 and 3 <= y < 17:
            if not hot:
                return (96, 96, 96) if (cx + y + index) % 5 else (160, 160, 160)
            return ((index * 67) % 200, (index * 31) % 200, (index * 101) % 200)
        return (255, 0, 255)
    return pixel

def logo(size):
    def pixel(x, y):
        frame, fy = divmod(y, size)
        if abs(x - size // 2) + abs(fy - size // 2) < 4 + frame % (size // 2 - 4):
            return (60, 160, 255)
        return (0, 0, 0)
    return pixel

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
bmp(os.path.join(out, 'strip.bmp'), 920, 20, strip(False))
bmp(os.path.join(out, 'hot.bmp'), 920, 20, strip(True))
for size in (38, 26, 22):
    bmp(os.path.join(out, 'logo%d.bmp' % size), size, size * 41, logo(size))
with open(os.path.join(out, 'browseui.rc'), 'w') as f:
    f.write('276 BITMAP "strip.bmp"\n277 BITMAP "hot.bmp"\n304 BITMAP "logo38.bmp"\n'
            '305 BITMAP "logo26.bmp"\n306 BITMAP "logo22.bmp"\n')

SEP = 'MENUITEM "", -1, 0x800'
def item(text, number):
    return 'MENUITEM "%s", %d' % (text, number)
def popup(text, number, children):
    return 'POPUP "%s", %d\nBEGIN\n%s\nEND' % (text, number, '\n'.join(children))
go = [item('&Back', 0xA121), item('&Forward', 0xA122), item('&Up One Level', 0xA022), SEP,
      item('&Home Page', 0xA125), item('&Mail', 0xA12A), item('My &Computer', 0xA132)]
menu = [
    popup('&File', 0x8000, [SEP, item('Work Offline', 0xA026), item('&Close', 0xA021)]),
    popup('&Edit', 0x8040, [SEP]),
    popup('&View', 0x8080, [popup('&Toolbars', 0xA201, [SEP]), item('Status &Bar', 0xA202),
        popup('&Explorer Bar', 0xA230, [item('&Search', 0xA231), item('F&olders', 0xA235),
                                        'MENUITEM "", 41530, 0x800']),
        'MENUITEM "", 32897, 0x800', popup('G&o To', 0x8150, go), item('&Refresh', 0xA220),
        item('Java Console', 0xA21C), item('Folder &Options...', 0xA123),
        item('Internet Options...', 0xA171)]),
    popup('&Go', 0x8150, go),
    popup('F&avorites', 0x8170, [item('&Add to Favorites...', 0xA173),
        item('&Organize Favorites...', 0xA172), SEP, item('(Empty)', 0xA17E)]),
    popup('&Tools', 0x80C0, [item('Folder &Options...', 0xA123)]),
    popup('&Help', 0x8100, [item('&About', 0xA102)]),
]
with open(os.path.join(out, 'browselc.rc'), 'w') as f:
    f.write('266 MENUEX\nBEGIN\n%s\nEND\n' % '\n'.join(menu))
    # the Toolbars submenu's items, at 98's numbers
    f.write('264 MENUEX\nBEGIN\n%s\nEND\n' % popup('', 0, [item('&Menu Bar', 0xA20A),
        item('&Standard Buttons', 0xA204), item('&Address Bar', 0xA205), item('&Links', 0xA206),
        'MENUITEM "", 41480, 0x800', item('&Customize...', 0xA21D), item('&Text Labels', 0xA207),
        item('&Go Button', 0xA20B)]))

# shell32: the folder view's menu (216) and the status bar strings, in our own words
def sub(text, number, children):
    return popup(text, number, children)
view_menu = [
    sub('', 0x8000, [item('Create &Shortcut', 0x7010), item('&Delete', 0x7011), item('Rena&me', 0x7012),
                     item('P&roperties', 0x7013)]),
    sub('', 0x8040, [item('&Undo', 0x701B), SEP, item('Cu&t', 0x7018), item('&Copy', 0x7019),
                     item('&Paste', 0x701A), item('Paste &Shortcut', 0x701C), SEP,
                     item('Select &All', 0x7021), item('&Invert Selection', 0x7022)]),
    sub('', 0x8080, [item('Lar&ge Icons', 0x7029), item('S&mall Icons', 0x702A), item('&List', 0x702B),
                     item('&Details', 0x702C), SEP, item('&Customize this Folder...', 0x702F), SEP,
                     popup('Arrange &Icons', 0x7001, [item('&Auto Arrange', 0x7041)]),
                     item('Line &Up Icons', 0x7042)]),
    sub('', 0x8100, [item('&Help Topics', 0x7051)]),
]
folder_menu = [popup('', 0, [
    popup('&View', 28674, [item('Lar&ge Icons', 0x7029), item('S&mall Icons', 0x702A), item('&List', 0x702B),
                           item('&Details', 0x702C)]), SEP, item('&Customize this Folder...', 0x702F), SEP,
    item('S&how Icons', 0x7043), popup('Arrange &Icons', 0x7001, [item('&Auto Arrange', 0x7041)]),
    item('Line &Up Icons', 0x7042), SEP, item('Re&fresh', 0x7103), SEP, item('&Paste', 0x701A),
    item('Paste &Shortcut', 0x701C), item('&Undo', 0x701B)])]
with open(os.path.join(out, 'shell32.rc'), 'w') as f:
    f.write('216 MENUEX\nBEGIN\n%s\nEND\n' % '\n'.join(view_menu))
    f.write('215 MENUEX\nBEGIN\n%s\nEND\n' % '\n'.join(folder_menu))
    f.write('STRINGTABLE\nBEGIN\n 6467 "%s object(s)"\n 6468 "%s object(s) selected"\n'
            ' 4172 " (Disk free space: %s)"\n 9216 "My Computer"\nEND\n')

# the Find window: dialogs with 98's numbers and control numbers, our own layout
def dialog(number, w, h, title, controls, style=0x90C800C0):
    text = '%d DIALOGEX 0, 0, %d, %d\nSTYLE 0x%08X\nCAPTION "%s"\nFONT 8, "MS Shell Dlg"\nBEGIN\n' % (number, w, h, style, title)
    for ident, cls, label, style_, x, y, cx, cy in controls:
        text += ' CONTROL "%s", %d, "%s", 0x%08X, %d, %d, %d, %d\n' % (label, ident, cls, style_ | 0x50000000, x, y, cx, cy)
    return text + 'END\n'
find = dialog(1062, 290, 184, 'Find File', [
    (12320, 'SysTabControl32', '', 0x10000, 6, 6, 214, 94), (14080, 'Button', 'F&ind Now', 0x10001, 230, 18, 52, 14),
    (14081, 'Button', 'Sto&p', 0x10000, 230, 36, 52, 14), (14083, 'Button', 'Ne&w Search', 0x10000, 230, 54, 52, 14),
    (106, 'SysAnimate32', '', 0x2, 230, 70, 1, 1), (100, 'msctls_statusbar32', '', 0x113, 0, 0, 10, 10)])
child = 0x80C800C4  # pop-up with a caption, as 98's tab pages are
names = dialog(1066, 212, 88, 'Name && Location', [
    (65535, 'Static', '&Named:', 0, 7, 13, 50, 8), (14096, 'ComboBox', '', 0x210042, 62, 11, 142, 80),
    (65535, 'Static', '&Containing text:', 0, 7, 31, 52, 8), (14113, 'Edit', '', 0x810080, 62, 28, 142, 14),
    (65535, 'Static', '&Look in:', 0, 7, 49, 40, 8), (12290, 'ComboBoxEx32', '', 0x210052, 62, 47, 142, 180),
    (12288, 'Button', '&Browse...', 0x10000, 154, 66, 50, 14), (14097, 'Button', 'Include &subfolders', 0x10003, 38, 68, 90, 10)], child)
date = dialog(1068, 212, 88, 'Date', [
    (14128, 'Button', '&All files', 0x30009, 7, 6, 60, 10), (14129, 'Button', 'Fi&nd all files', 0x9, 7, 20, 52, 10),
    (14139, 'ComboBox', '', 0x30003, 62, 18, 70, 90), (14132, 'Button', '&between', 0x30009, 18, 36, 43, 10),
    (14131, 'Button', 'during the previou&s', 0x10009, 18, 52, 74, 10), (14130, 'Button', '&during the previous', 0x10009, 18, 69, 74, 10),
    (14137, 'SysDateTimePick32', '', 0x30010, 62, 34, 61, 14), (14138, 'SysDateTimePick32', '', 0x10010, 144, 34, 61, 14),
    (14135, 'Edit', '', 0x810080, 95, 50, 36, 14), (14136, 'msctls_updown32', '', 0xb6, 122, 51, 8, 12),
    (14133, 'Edit', '', 0x810080, 95, 67, 36, 14), (14134, 'msctls_updown32', '', 0xb6, 123, 68, 8, 12)], child)
advanced = dialog(1067, 212, 88, 'Advanced', [
    (65535, 'Static', 'Of &type:', 0, 7, 14, 40, 8), (14112, 'ComboBox', '', 0x210143, 60, 12, 144, 130),
    (65535, 'Static', '&Size is:', 0, 7, 33, 30, 8), (14114, 'ComboBox', '', 0x210003, 60, 30, 45, 60),
    (14115, 'Edit', '', 0x810000, 110, 30, 51, 14), (14116, 'msctls_updown32', '', 0xb6, 146, 30, 8, 12)], child)
find_menu = '303 MENU\nBEGIN\n' + ''.join('POPUP "%s"\nBEGIN\n%sEND\n' % (name, ''.join(items)) for name, items in [
    ('&File', ['MENUITEM "Open Conta&ining Folder", 40960\n', 'MENUITEM "&Close", 40964\n']),
    ('&Edit', ['MENUITEM SEPARATOR\n']), ('&View', ['MENUITEM SEPARATOR\n']),
    ('&Options', ['MENUITEM "&Case Sensitive", 40961\n'])]) + 'END\n'
with open(os.path.join(out, 'shell32.rc'), 'a') as f:
    f.write(find + names + date + advanced + find_menu)
    f.write('STRINGTABLE\nBEGIN\n 4125 "Too many files."\n 4131 "Folder"\n 4134 "Find Files"\n 4135 "No folder %1."\n'
            ' 4138 "Bad date."\n 4139 "At least"\n 4140 "At most"\n 4141 "Clear the search?"\n 4142 "All Files and Folders"\n'
            ' 4143 "Out of memory."\n 4162 "Desktop"\n 4188 "Modified;Created;Last accessed"\n 8976 "Name"\n 8977 "In Folder"\n'
            ' 8978 "Size"\n 8979 "Type"\n 8980 "Modified"\n 9100 "My Documents"\n 9232 "%d file(s) found"\n 9234 "Searching %s"\n'
            ' 9236 "%1Files named %3"\n 9243 "%1All Files"\n 9246 "Find: "\n 9247 "Where to search."\n 9250 "Local drives (%1)"\n'
            'END\n')

# Start's Find submenu: 98's menu numbers, setup-script name and string number
with open(os.path.join(out, 'shell32.rc'), 'a') as f:
    f.write('229 MENU\nBEGIN\nPOPUP ""\nBEGIN\n MENUITEM "&Files or Folders (stand-in)", 4\n'
            ' MENUITEM "&Computer (stand-in)", 5\nEND\nEND\n')
with open(os.path.join(out, 'browseui.inf'), 'w', newline='\r\n') as f:
    f.write('[Strings]\nWEB_SEARCH_EXT_MENU     = "On the &Internet (stand-in)"\n')
with open(os.path.join(out, 'browseui.rc'), 'a') as f:
    f.write('REGINST REGINST "browseui.inf"\n')
with open(os.path.join(out, 'wab32res.rc'), 'w') as f:
    f.write('STRINGTABLE\nBEGIN\n 1645 "&People (stand-in)"\nEND\n')

# explorer: the Start and taskbar menus with 98's command numbers, our own words
bmp(os.path.join(out, 'flag.bmp'), 16, 16, lambda x, y: (192, 192, 192) if x + y < 8 else (0, 128, 0))
bmp(os.path.join(out, 'banner.bmp'), 21, 233, lambda x, y: (0, 0, 64 + y * 3 // 4))
def stand(text, children):
    return 'POPUP %s\nBEGIN\n%s\nEND' % (text, '\n'.join(children))
start = [SEP, stand('"&Programs", 504', [item('(Empty)', 513)]), stand('"F&avorites", 507', [item('(Empty)', 515)]),
    stand('"&Documents", 501', [item('(Empty)', 514)]),
    stand('"&Settings", 508', [item('&Control Panel', 505), item('&Printers', 510),
        item('&Taskbar...', 413), item('&Folder Options...', 555),
        stand('"&Active Desktop", 556', [item('View as &Web Page', 554), item('&Customize...', 552),
            item('&Update Now', 553)]), SEP, item('Update stand-in...', 414)]),
    stand('"&Find", 520', [SEP]), item('&Help', 503), item('&Run...', 401), 'MENUITEM "", 450, 0x800',
    item('&Log Off %s...', 402), item('Suspe&nd', 409), item('&Eject PC', 410), item('Sh&ut Down...', 506)]
taskbar = [item('&Adjust Date/Time', 408), item('Ca&scade Windows', 403), item('Tile &Horizontally', 404),
    item('Tile V&ertically', 405), SEP, item('&Minimize All Windows', 415), item('&Undo', 416), SEP,
    item('P&roperties', 413)]
with open(os.path.join(out, 'explorer.rc'), 'w') as f:
    f.write('204 MENUEX\nBEGIN\n%s\nEND\n' % stand('"", 0', start))
    f.write('205 MENUEX\nBEGIN\n%s\nEND\n' % stand('"", 0', taskbar))
    f.write('143 BITMAP "flag.bmp"\n157 BITMAP "banner.bmp"\nSTRINGTABLE\nBEGIN\n 578 "Start"\nEND\n')

# Folder Options: shd401lc's dialog and control numbers, our own layout
radio, group, button = 0x10009, 0x7, 0x10000
options = dialog(29957, 240, 190, 'General', [
    (30080, 'Static', 'Stand-in General page', 0, 7, 8, 220, 10), (30087, 'Button', 'Windows Desktop Update', group, 7, 22, 226, 80),
    (30083, 'Button', '&Web style', radio, 14, 36, 120, 10), (30084, 'Button', '&Classic style', radio, 14, 52, 120, 10),
    (30085, 'Button', 'C&ustom', radio, 14, 68, 120, 10), (30086, 'Button', '&Settings...', button, 150, 66, 60, 14)], child)
custom = dialog(29958, 240, 190, 'Custom Settings', [
    (30104, 'Button', 'Desktop: web', 0x30009, 7, 8, 100, 10), (30105, 'Button', 'Desktop: classic', 0x9, 120, 8, 100, 10),
    (30096, 'Button', 'Same window', 0x30009, 7, 24, 100, 10), (30097, 'Button', 'Own window', 0x9, 120, 24, 100, 10),
    (30098, 'Button', 'All web pages', 0x30009, 7, 40, 100, 10), (30099, 'Button', 'Chosen only', 0x9, 120, 40, 100, 10),
    (30100, 'Button', 'Single-click', 0x30009, 7, 56, 100, 10), (30101, 'Button', 'Underline always', 0x30009, 20, 70, 100, 10),
    (30102, 'Button', 'Underline on point', 0x9, 20, 84, 100, 10), (30103, 'Button', 'Double-click', 0x10009, 7, 98, 100, 10),
    (1, 'Button', 'OK', 0x10001, 120, 170, 50, 14), (2, 'Button', 'Cancel', button, 180, 170, 50, 14)])
viewpage = dialog(29960, 240, 190, 'View', [
    (30123, 'Button', '&Like Current Folder', button, 14, 16, 90, 14), (30122, 'Button', '&Reset All Folders', button, 120, 16, 90, 14),
    (30120, 'SysTreeView32', '', 0x810020, 7, 40, 226, 120), (30121, 'Button', 'Restore &Defaults', button, 160, 166, 70, 14)], child)
types = dialog(1054, 240, 190, 'File Types', [
    (1000, 'SysListView32', '', 0x810001, 7, 12, 160, 80), (1001, 'Button', '&New Type...', button, 174, 12, 60, 14),
    (1002, 'Button', '&Remove', button, 174, 30, 60, 14), (1003, 'Button', '&Edit...', button, 174, 48, 60, 14),
    (1004, 'Static', '', 0x3, 12, 104, 20, 20), (1006, 'Static', '', 0, 70, 104, 150, 10),
    (1012, 'Static', '', 0, 70, 120, 150, 10), (1007, 'Static', '', 0x3, 12, 140, 20, 20),
    (1009, 'Static', '', 0, 70, 142, 150, 10)], child)
newitem = dialog(29954, 290, 187, 'New Active Desktop Item', [
    (65535, 'Static', 'Stand-in: the location of the new item', 0, 99, 31, 183, 10), (30074, 'Edit', '', 0x810080, 99, 45, 183, 14),
    (30075, 'Button', '&Browse...', button, 99, 63, 50, 14), (1, 'Button', 'OK', 0x10001, 177, 166, 50, 14),
    (2, 'Button', 'Cancel', button, 233, 166, 50, 14)])
confirm = dialog(29959, 215, 133, 'Single-click', [
    (65535, 'Static', 'Stand-in: use single-click?', 0, 37, 57, 163, 9), (30112, 'Button', '&Yes', 0x30009, 37, 71, 78, 10),
    (30113, 'Button', '&No', 0x9, 37, 85, 61, 10), (1, 'Button', 'OK', 0x10001, 102, 112, 50, 14),
    (30114, 'Button', '&More Info', button, 158, 112, 50, 14)])
with open(os.path.join(out, 'shd401lc.rc'), 'w') as f:
    f.write(options + custom + viewpage + types + newitem + confirm)
    f.write('STRINGTABLE\nBEGIN\n 30272 "Folder Options"\n 30275 "Folder views"\n 30276 "Use this view everywhere?"\n'
            ' 30277 "Reset every folder view?"\n'
            ' 30253 "Delete this item?"\n 30261 "Reset the desktop items?"\n 30274 "Customize Desktop"\n'
            ' 30301 "Enable the Active Desktop?"\nEND\n')

# the advanced settings' registration script, in our own words, as shdoc401 carries one
advanced = r'''[Version]
Signature="$CHICAGO$"
[RegShell32NT]
[RegShell32Part2]
HKLM,"%E%\Advanced\Folder","Type",,"group"
HKLM,"%E%\Advanced\Folder","Text",,"Stand-in files and folders"
HKLM,"%E%\Advanced\Folder","Bitmap",,"%_MOD_PATH%,0"
HKLM,"%E%\Advanced\Folder\Hidden","Type",,"group"
HKLM,"%E%\Advanced\Folder\Hidden","Text",,"Hidden files"
HKLM,"%E%\Advanced\Folder\Hidden\SHOWALL","Type",,"radio"
HKLM,"%E%\Advanced\Folder\Hidden\SHOWALL","Text",,"Show all files"
HKLM,"%E%\Advanced\Folder\Hidden\SHOWALL","HKeyRoot",%DW%,0x80000001
HKLM,"%E%\Advanced\Folder\Hidden\SHOWALL","RegPath",,"%E%\Advanced"
HKLM,"%E%\Advanced\Folder\Hidden\SHOWALL","ValueName",,"Hidden"
HKLM,"%E%\Advanced\Folder\Hidden\SHOWALL","CheckedValue",%DW%,0x00000001
HKLM,"%E%\Advanced\Folder\Hidden\SHOWALL","DefaultValue",%DW%,0x00000000
HKLM,"%E%\Advanced\Folder\Hidden\NOHIDDEN","Type",,"radio"
HKLM,"%E%\Advanced\Folder\Hidden\NOHIDDEN","Text",,"Do not show hidden files"
HKLM,"%E%\Advanced\Folder\Hidden\NOHIDDEN","HKeyRoot",%DW%,0x80000001
HKLM,"%E%\Advanced\Folder\Hidden\NOHIDDEN","RegPath",,"%E%\Advanced"
HKLM,"%E%\Advanced\Folder\Hidden\NOHIDDEN","ValueName",,"Hidden"
HKLM,"%E%\Advanced\Folder\Hidden\NOHIDDEN","CheckedValue",%DW%,0x00000002
HKLM,"%E%\Advanced\Folder\Hidden\NOHIDDEN","DefaultValue",%DW%,0x00000000
HKLM,"%E%\Advanced\Visual","Type",,"group"
HKLM,"%E%\Advanced\Visual","Text",,"Stand-in visual settings"
HKLM,"%E%\Advanced\Visual\DragFullWin","Type",,"checkbox"
HKLM,"%E%\Advanced\Visual\DragFullWin","Text",,"Show contents while dragging"
HKLM,"%E%\Advanced\Visual\DragFullWin","HKeyRoot",%DW%,0x80000001
HKLM,"%E%\Advanced\Visual\DragFullWin","RegPath",,"Control Panel\Desktop"
HKLM,"%E%\Advanced\Visual\DragFullWin","ValueName",,"DragFullWindows"
HKLM,"%E%\Advanced\Visual\DragFullWin","CheckedValue",,"1"
HKLM,"%E%\Advanced\Visual\DragFullWin","UncheckedValue",,"0"
HKLM,"%E%\Advanced\Visual\DragFullWin","SPIAction",%DW%,0x00000025
[Strings]
E="Software\Microsoft\Windows\CurrentVersion\Explorer"
DW=0x00010001
'''
with open(os.path.join(out, 'shdoc401.inf'), 'w', newline='\r\n') as f:
    f.write(advanced)
background = dialog(29952, 252, 218, 'Background', [
    (30053, 'BackgroundPreview2', '', 0x20000, 63, 4, 125, 107), (30054, 'Button', 'Wallpaper', 0x7, 7, 118, 238, 93),
    (30048, 'SysListView32', '', 0x83c00d, 14, 144, 166, 59), (30049, 'Button', '&Browse...', 0x10000, 187, 144, 50, 14),
    (30050, 'Button', '&Pattern...', 0x10000, 187, 162, 50, 14), (30055, 'Static', '&Display:', 0x20000, 187, 181, 50, 10),
    (30051, 'ComboBox', '', 0x210003, 187, 191, 50, 40)], child)
webpage = dialog(29953, 252, 218, 'Web', [
    (30069, 'ComponentPreview', '', 0x20000, 63, 4, 125, 107), (30071, 'Button', '&View as a web page', 0x10003, 14, 114, 140, 9),
    (30064, 'SysListView32', '', 0x83c00d, 14, 124, 168, 65), (30065, 'Button', '&New...', 0x10000, 188, 124, 50, 14),
    (30066, 'Button', '&Delete', 0x10000, 188, 141, 50, 14), (30067, 'Button', '&Properties', 0x10000, 188, 158, 50, 14),
    (30068, 'Button', '&Reset All', 0x10000, 188, 175, 50, 14), (30072, 'Button', '&Folder Options', 0x10000, 181, 200, 64, 14)], child)
with open(os.path.join(out, 'shdoc401.rc'), 'w') as f:
    f.write('REGINST REGINST "shdoc401.inf"\n' + background + webpage)

# Run and Shut Down: 98's numbers, our own layout
run = dialog(1003, 227, 85, 'Run', [
    (12289, 'Static', 'Stand-in Run: type the name of a program', 0, 36, 11, 182, 18), (12305, 'Static', '&Open:', 0, 7, 39, 24, 10),
    (12298, 'ComboBox', '', 0x210842, 36, 37, 183, 100), (1, 'Button', 'OK', 0x10001, 62, 63, 50, 14),
    (2, 'Button', 'Cancel', 0x10000, 116, 63, 50, 14), (12288, 'Button', '&Browse...', 0x10000, 170, 63, 50, 14)])
off = dialog(1064, 211, 139, 'Shut Down Windows', [
    (65535, 'Static', 'Stand-in: what should the computer do?', 0, 38, 11, 151, 10),
    (14340, 'Button', 'S&tand by', 0x30009, 38, 27, 155, 10), (14341, 'Button', 'Stand by (no wake)', 0x9, 38, 39, 155, 10),
    (14342, 'Button', 'H&ibernate', 0x9, 38, 51, 155, 10), (14336, 'Button', '&Shut down', 0x9, 38, 63, 155, 10),
    (14337, 'Button', '&Restart', 0x9, 38, 75, 155, 10), (14339, 'Button', 'MS-DOS', 0x9, 38, 87, 175, 10),
    (14338, 'Button', '&Log off', 0x9, 38, 99, 175, 10), (1, 'Button', 'OK', 0x30001, 39, 120, 52, 14),
    (2, 'Button', 'Cancel', 0x10000, 95, 120, 52, 14), (9, 'Button', '&Help', 0x10000, 151, 120, 52, 14)])
with open(os.path.join(out, 'shell32.rc'), 'a') as f:
    f.write(run + off)

# the rest of Display Properties: desk.cpl's and plustab.dll's numbers, our own layout
bmp(os.path.join(out, 'monitor.bmp'), 184, 170,
    lambda x, y: (0, 128, 128) if 16 <= x < 168 and 17 <= y < 129 else
                 (96, 96, 96) if 8 <= x < 176 and 9 <= y < 137 else (255, 0, 255))
combo, check, push, edit = 0x210003, 0x10003, 0x10000, 0x810080
saver = dialog(150, 252, 218, 'Screen Saver', [
    (1002, 'Static', '', 0x20e, 63, 4, 125, 107), (1000, 'ComboBox', '', 0x230103, 13, 124, 115, 90),
    (1003, 'Button', 'Se&ttings...', push, 132, 123, 50, 14), (1004, 'Button', 'Pre&view', push, 186, 123, 50, 14),
    (1020, 'Button', '&Password protected', check, 13, 144, 80, 9), (1021, 'Button', '&Change...', push, 96, 141, 50, 14),
    (1006, 'Edit', '', edit, 173, 142, 30, 12), (1007, 'msctls_updown32', '', 0x36, 203, 142, 11, 12),
    (1005, 'Static', '', 0x20e, 13, 174, 74, 27), (1014, 'Button', '&Settings...', push, 185, 198, 50, 14)], child)
look = dialog(152, 252, 218, 'Appearance', [
    (1470, 'LookPreview', '', 0, 7, 5, 238, 120), (1400, 'ComboBox', '', 0x210103, 7, 140, 131, 120),
    (1401, 'Button', 'Sa&ve As...', push, 142, 140, 50, 14), (1402, 'Button', '&Delete', push, 195, 140, 50, 14),
    (1403, 'ComboBox', '', 0x210103, 7, 169, 131, 100), (1450, 'Static', 'Size', 0, 142, 159, 16, 9),
    (1404, 'Edit', '', edit, 142, 169, 38, 13), (1411, 'msctls_updown32', '', 0x36, 172, 169, 10, 13),
    (1451, 'Static', 'Color', 0, 184, 159, 20, 9), (1412, 'Button', '', 0x1000b, 184, 169, 28, 13),
    (1455, 'Static', 'Color 2', 0, 216, 159, 28, 9), (1600, 'Button', '', 0x1000b, 216, 169, 28, 13),
    (1407, 'ComboBox', '', 0x210102, 7, 198, 131, 100), (1408, 'ComboBox', '', 0x210102, 142, 198, 38, 80),
    (1413, 'Button', '', 0x1000b, 184, 198, 28, 13), (1409, 'Button', 'B', 0x11002, 216, 198, 14, 13),
    (1410, 'Button', 'I', 0x11002, 230, 198, 14, 13)], child)
screen = dialog(159, 252, 218, 'Settings', [
    (1205, 'Static', '', 0x20e, 63, 14, 125, 107), (1812, 'Static', 'Display:', 0, 7, 124, 238, 8),
    (1811, 'Static', '', 0, 7, 134, 238, 16), (1807, 'ComboBox', '', 0x210003, 13, 164, 103, 80),
    (1808, 'msctls_trackbar32', '', 0x10001, 156, 164, 58, 15), (1207, 'Static', '', 0x1, 136, 182, 100, 10),
    (1802, 'Button', 'A&dvanced...', push, 192, 200, 52, 14)], child)
keep = dialog(161, 233, 57, 'Stand-in keep', [(6, 'Button', '&Yes', push, 121, 36, 50, 14),
    (7, 'Button', '&No', 0x10001, 175, 36, 50, 14)])
savename = dialog(162, 233, 57, 'Save Scheme', [(1401, 'Edit', '', edit, 7, 16, 217, 14),
    (1, 'Button', 'OK', 0x10001, 121, 36, 50, 14), (2, 'Button', 'Cancel', push, 175, 36, 50, 14)])
texts = {1100: '(None)', 1220: 'Restored.', 1221: 'Cannot.', 1224: '%d by %d pixels', 1227: 'Other...',
         1250: 'Stand-in: resizing.', 1251: 'Stand-in: wait.', 1200: 'Monochrome', 1201: '16 Color',
         1202: '256 Color', 1204: 'High Color', 1206: 'True Color (24 bit)', 1208: 'True Color (32 bit)',
         1450: 'Active Window', 1451: 'Inactive Window', 1454: 'Normal', 1455: 'Disabled', 1456: 'Selected',
         1457: 'Message Box', 1458: 'OK', 1460: 'Window Text', 1461: 'Message Text'}
for number, name in zip(range(1401, 1424), ['Desktop', 'Inactive Title Bar', 'Inactive Border', 'Active Title Bar',
        'Active Border', 'Menu', 'Selected Items', 'Window', 'Scrollbar', '3D Objects', 'Palette Title', 'Icon Title',
        'Caption Buttons', 'Disabled Item', 'Message', 'Scroll Buttons', 'Background', 'Small Button', 'Unused',
        'Spacing X', 'Spacing Y', 'ToolTip', 'Icon']):
    texts.setdefault(number, name)
with open(os.path.join(out, 'deskcpl.rc'), 'w') as f:
    f.write(saver + look + screen + keep + savename + '1250 BITMAP "monitor.bmp"\n124 BITMAP "flag.bmp"\nSTRINGTABLE\nBEGIN\n')
    f.write(''.join(' %d "%s"\n' % pair for pair in sorted(texts.items())) + 'END\n')
effects = dialog(101, 252, 218, 'Effects', [
    (1005, 'SysListView32', '', 0x83c804, 15, 17, 221, 56), (1004, 'Button', '&Change Icon...', push, 111, 79, 60, 15),
    (1009, 'Button', 'D&efault Icon', push, 176, 79, 60, 15), (1003, 'Button', '&Hide icons', check, 15, 102, 210, 10),
    (1010, 'Button', 'Use &large icons', check, 15, 139, 210, 10), (1002, 'Button', 'All &colors', check, 15, 151, 210, 10),
    (1006, 'Button', 'Ani&mate', 0x10005, 15, 163, 210, 10), (1007, 'Button', '&Smooth', check, 15, 175, 210, 10),
    (1008, 'Button', 'Show &contents', check, 15, 187, 210, 10)], child)
with open(os.path.join(out, 'plustab.rc'), 'w') as f:
    f.write(effects + 'STRINGTABLE\nBEGIN\n 10 "My Computer"\n 11 "Network Neighborhood"\n 12 "Recycle Bin (full)"\n'
            ' 13 "Recycle Bin (empty)"\n 23 "My Documents"\nEND\n')
# one colour scheme in 98's registry format
font = struct.pack('<5i8B32s', -11, 0, 0, 0, 400, 0, 0, 0, 0, 0, 0, 0, 0, b'MS Sans Serif')
metrics = struct.pack('<6i', 340, 1, 16, 16, 18, 18) + font + struct.pack('<2i', 12, 15) + font + \
    struct.pack('<2i', 18, 18) + font * 3
colours = [0xc0c0c0, 0x402040, 0x800000, 0x808080, 0xc0c0c0, 0xffffff, 0, 0, 0, 0xffffff, 0xc0c0c0, 0xc0c0c0,
           0x808080, 0x800000, 0xffffff, 0xc0c0c0, 0x808080, 0x808080, 0, 0xc0c0c0, 0xffffff, 0, 0xdfdfdf, 0,
           0xe1ffff, 0xb5b5b5, 0x800000, 0xd08410, 0xb5b5b5]
scheme = struct.pack('<I', 4) + metrics + font + struct.pack('<29I', *colours)
assert len(scheme) == 520
with open(os.path.join(out, 'shell2.inf'), 'w', newline='\r\n') as f:
    f.write('[version]\nsignature="$CHICAGO$"\n[schemes.reg]\nHKCU,"%%CP%%",%%NAME%%,1,%s\n'
            '[Strings]\nCP="Control Panel\\Appearance\\Schemes"\nNAME="Stand-in Plum"\n'
            % ','.join('%02x' % b for b in scheme))

# the preview control's type library, in our own words, under 98's class
with open(os.path.join(out, 'webvw.idl'), 'w') as f:
    f.write('''[uuid(cd603fc0-1f11-11d1-9e88-00c04fdcab92), version(1.0)]
library WEBVWLib
{
    importlib("stdole2.tlb");
    [uuid(5a0e9c11-2f3b-4c58-9d3a-6b1f0e7a9801)] dispinterface IThumbCtl
    { properties: methods: [id(1)] VARIANT_BOOL displayFile(BSTR path); [id(2)] VARIANT_BOOL haveThumbnail(); };
    [uuid(5a0e9c11-2f3b-4c58-9d3a-6b1f0e7a9802)] dispinterface DThumbCtlEvents
    { properties: methods: [id(200)] void OnThumbnailReady(); };
    [uuid(1d2b4f40-1f10-11d1-9e88-00c04fdcab92)] coclass ThumbCtl
    { [default] dispinterface IThumbCtl; [default, source] dispinterface DThumbCtlEvents; };
};
''')
with open(os.path.join(out, 'webvw.rc'), 'w') as f:
    f.write('1 TYPELIB "webvw.tlb"\n')

# stand-in web view templates using the same objects, fields and script calls as 98's
web = os.path.join(out, 'Web')
os.makedirs(web, exist_ok=True)
bmp(os.path.join(web, 'wvleft.bmp'), 200, 220, lambda x, y: (120 + y // 2, 170 + y // 3, 255) if x + y < 260 else (255, 255, 255))
page = r"""<html><head><base href="%THISDIRPATH%\">
<style>body{font:8pt verdana;margin:0} #FileList{position:absolute;left:30%;top:0;width:70%;height:100%}
#Panel{position:absolute;width:30%;height:100%;overflow:auto} p{margin-left:15px}</style>
<script language="JavaScript">
function FixSize() { var cw = document.body.clientWidth;
  if (cw < 400) { document.all.Panel.style.visibility = "hidden"; document.all.MiniBanner.style.visibility = "visible";
    document.all.FileList.style.pixelLeft = 0; }
  else { document.all.MiniBanner.style.visibility = "hidden"; document.all.Panel.style.visibility = "visible";
    document.all.FileList.style.pixelLeft = document.all.Panel.style.pixelWidth; }
  document.all.FileList.style.pixelWidth = cw - document.all.FileList.style.pixelLeft;
  document.all.FileList.style.pixelHeight = document.body.clientHeight; }
function Init() { window.onresize = FixSize; FixSize(); Info.innerHTML = "Stand-in page: nothing selected"; }
</script>
<script language="JavaScript" for="FileList" event="SelectionChanged">
  var count = FileList.SelectedItems().Count;
  var text = "Selection event: " + count + " item(s)";
  if (count == 1) { var item = FileList.SelectedItems().Item(0);
    text += "<br><b>" + FileList.Folder.GetDetailsOf(item, 0) + "</b><br>" + FileList.Folder.GetDetailsOf(item, 2);
    if (document.all.PieChart && item.Path.length < 4 && PieChart.displayFile(item.Path)) text += "<br>Used " + PieChart.usedSpace; }
  Info.innerHTML = text;
  document.all.Thumb.style.display = "none";
  if (count == 1) Thumb.displayFile(FileList.SelectedItems().Item(0).Path);
</script>
<script language="JavaScript" for="Thumb" event="OnThumbnailReady">
  if (document.all.Thumb.haveThumbnail()) document.all.Thumb.style.display = "";
</script></head>
<body scroll=no onload="Init()">
<div ID="MiniBanner" style="visibility: hidden; position: absolute; width: 100%; height: 32px">%THISDIRNAME%</div>
<div id=Panel style="background: white URL(file://%TEMPLATEDIR%\wvleft.bmp) no-repeat">
<p><object classid="clsid:E5DF9D10-3B52-11D1-83E8-00A0C90DC849" width=32 height=32></object>
<p><b>%THISDIRNAME%</b><p><span id=Info></span>
<p><object id="PieChart" classid="clsid:1D2B4F40-1F10-11D1-9E88-00C04FDCAB92" width=100 height=50></object>
<p><object id="Thumb" classid="clsid:1D2B4F40-1F10-11D1-9E88-00C04FDCAB92" style="width: 160px; height: 160px; display: none"></object></div>
<object id=FileList border=0 tabindex=1 classid="clsid:1820FED0-473E-11D0-A96C-00C04FD705A2"></object>
</body></html>
"""
for name in ('FOLDER.HTT', 'MYCOMP.HTT'):
    with open(os.path.join(web, name), 'w') as f:
        f.write(page)
