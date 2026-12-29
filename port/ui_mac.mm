// La barra de menús y la ventana de Ajustes, en AppKit. SDL reparte los sucesos (NSApp sendEvent) a las dos ventanas.
#import <Cocoa/Cocoa.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "ajustes.h"
#include "actualizar.h"
#include <SDL3/SDL.h>
#include "SDL3-3.4.22/src/events/scancodes_darwin.h"
#include <Carbon/Carbon.h>
void cart_save();
bool cart_busy();

static NSString* S(const std::string& s) { return [NSString stringWithUTF8String:s.c_str()]; }
static SDL_Window* g_win;
static const char* const kLayout[NLAY] = {"Una sobre otra", "Una al lado de otra", "Superior grande", "Inferior grande"};

static NSString* key_name(int sc) {
    switch (sc) {
    case 0: return @"—";
    case SDL_SCANCODE_RETURN: return @"Intro";
    case SDL_SCANCODE_BACKSPACE: return @"Retroceso";
    case SDL_SCANCODE_DELETE: return @"Suprimir";
    case SDL_SCANCODE_TAB: return @"Tabulador";
    case SDL_SCANCODE_SPACE: return @"Espacio";
    case SDL_SCANCODE_UP: return @"↑";
    case SDL_SCANCODE_DOWN: return @"↓";
    case SDL_SCANCODE_LEFT: return @"←";
    case SDL_SCANCODE_RIGHT: return @"→";
    case SDL_SCANCODE_LSHIFT: return @"Mayús izq.";
    case SDL_SCANCODE_RSHIFT: return @"Mayús der.";
    case SDL_SCANCODE_LCTRL: return @"Control izq.";
    case SDL_SCANCODE_RCTRL: return @"Control der.";
    case SDL_SCANCODE_LALT: return @"Opción izq.";
    case SDL_SCANCODE_RALT: return @"Opción der.";
    case SDL_SCANCODE_CAPSLOCK: return @"Bloq Mayús";
    }
    const char* n = SDL_GetKeyName(SDL_GetKeyFromScancode((SDL_Scancode)sc, SDL_KMOD_NONE, false));
    if (!n || !*n) n = SDL_GetScancodeName((SDL_Scancode)sc);
    return n && *n ? [NSString stringWithUTF8String:n] : [NSString stringWithFormat:@"Tecla %d", sc];
}
static NSString* pad_name(int c) {
    if (c < 0) return @"—";
    if (c >= 100) {
        static NSString* const ax[] = {@"Stick izq.", @"Stick izq.", @"Stick der.", @"Stick der.", @"Gatillo izq.", @"Gatillo der."};
        const int a = (c - 100) / 2, neg = c & 1;
        if (a >= 4) return ax[a];
        return [NSString stringWithFormat:@"%@ %@", ax[a], a & 1 ? (neg ? @"↑" : @"↓") : (neg ? @"←" : @"→")];
    }
    static NSString* const b[] = {@"Botón abajo", @"Botón derecho", @"Botón izquierdo", @"Botón arriba", @"Select / Atrás", @"Guía", @"Start / Menú",
        @"Pulsar stick izq.", @"Pulsar stick der.", @"L1 / LB", @"R1 / RB", @"Cruceta ↑", @"Cruceta ↓", @"Cruceta ←", @"Cruceta →"};
    return c < 15 ? b[c] : [NSString stringWithFormat:@"Botón %d", c + 1];
}

@interface Ctl : NSObject <NSWindowDelegate, NSMenuDelegate>
@property NSWindow* win;
@property NSMutableDictionary<NSNumber*, NSButton*>* cap;   // acción * 3 + columna
@property int waiting;                                      // el que espera tecla o botón; -1 ninguno
@property NSTextField *hint, *padLabel, *volText;
@property NSSlider* vol;
@property NSPopUpButton *lay, *res, *fast;
@property NSButton *mute, *bg, *integer;
@property NSMenu *backups, *layMenu;
@property NSTextField *upVer, *upText, *upNotes, *upLink;
@property NSButton *upCheck, *upGo, *upAuto;
@property NSProgressIndicator* upSpin;
@property NSTabViewController* tabs;
@end
static Ctl* g_ctl;

@implementation Ctl
- (void)refresh {
    if (!self.cap) return;
    for (NSNumber* n in self.cap) {
        const int i = n.intValue / 3, col = n.intValue % 3;
        NSButton* b = self.cap[n];
        const bool w = self.waiting == n.intValue;
        b.title = w ? (col == 2 ? @"Pulsa un botón…" : @"Pulsa una tecla…") : col == 2 ? pad_name(g_aj.pad[i]) : key_name(g_aj.key[i][col]);
        b.contentTintColor = w ? NSColor.controlAccentColor : nil;
    }
    self.hint.stringValue = self.waiting >= 0 ? @"Esc cancela. Otro clic en la casilla la deja vacía."
                                              : @"Haz clic en una casilla para cambiarla. Si ya se usaba en otra acción, se quita de allí.";
    int n = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&n);
    const char* pn = n > 0 ? SDL_GetGamepadNameForID(ids[0]) : nullptr;
    self.padLabel.stringValue = n > 0 ? [NSString stringWithFormat:@"Mando: %s. El stick izquierdo siempre mueve.", pn ? pn : "conectado"]
                                      : @"Mando: ninguno conectado (USB o Bluetooth).";
    SDL_free(ids);
    [self.lay selectItemAtIndex:g_aj.layout];
    [self.res selectItemWithTag:g_aj.scale3d];
    [self.fast selectItemWithTag:g_aj.fast];
    self.integer.state = g_aj.integer;
    self.bg.state = g_aj.pause_bg;
    self.mute.state = g_aj.mute;
    self.vol.intValue = g_aj.volume;
    self.volText.stringValue = [NSString stringWithFormat:@"%d %%", g_aj.volume];
}
- (void)refreshUp {
    if (!self.upText) return;
    const ActEstado s = act_state();
    const bool busy = s == ActMirando || s == ActBajando || s == ActPoniendo;
    self.upText.stringValue = act_text();
    self.upNotes.stringValue = act_notes().length > 900 ? [act_notes() substringToIndex:900] : act_notes();
    self.upNotes.hidden = !act_notes().length;
    self.upGo.enabled = s == ActHay;
    self.upCheck.enabled = !busy;
    self.upLink.enabled = !busy;
    if (busy) [self.upSpin startAnimation:nil]; else [self.upSpin stopAnimation:nil];
}
- (void)upCheckNow:(id)s {                                  // también al pulsar Intro en el enlace
    if (![self.upLink.stringValue isEqual:act_link()]) {
        if (!act_set_link(self.upLink.stringValue)) { self.upText.stringValue = @"Ese enlace no es válido: tiene que empezar por https://"; return; }
        self.upLink.stringValue = act_link();
    } else act_check(true);
}
- (void)upInstall:(id)s { act_install(); }
- (void)upAutoChanged:(id)s { act_set_auto(self.upAuto.state == NSControlStateValueOn); }
- (void)updates:(id)s {
    [self settings:nil];
    self.tabs.selectedTabViewItemIndex = 4;
    if (s) act_check(true);
}
- (void)capture:(NSButton*)b {
    if (self.waiting == b.tag) {                            // otro clic: vacía
        if (b.tag % 3 == 2) ajustes_bind_pad((int)b.tag / 3, -1); else ajustes_bind_key((int)b.tag / 3, b.tag % 3, 0);
        self.waiting = -1;
    } else self.waiting = (int)b.tag;
    [self refresh];
}
- (NSEvent*)key:(NSEvent*)e {
    if (self.waiting < 0 || !self.win.visible) return e;
    int code = e.keyCode;
    if (e.type == NSEventTypeFlagsChanged) {
        const NSEventModifierFlags f = e.modifierFlags;
        const bool down = (code == 56 || code == 60) ? f & NSEventModifierFlagShift : (code == 59 || code == 62) ? f & NSEventModifierFlagControl
                        : (code == 58 || code == 61) ? f & NSEventModifierFlagOption : false;
        if (!down) return e;
    } else if (e.modifierFlags & NSEventModifierFlagCommand) return e;
    if (code == 53) { self.waiting = -1; [self refresh]; return nil; }
    if (self.waiting % 3 == 2) return nil;                  // espera un botón del mando
    if ((code == 10 || code == 50) && KBGetLayoutType(LMGetKbdType()) == kKeyboardISO) code = 60 - code;   // (como SDL)
    const int sc = code < (int)SDL_arraysize(darwin_scancode_table) ? darwin_scancode_table[code] : 0;
    if (sc) { ajustes_bind_key(self.waiting / 3, self.waiting % 3, sc); self.waiting = -1; [self refresh]; }
    return nil;
}
- (void)windowWillClose:(NSNotification*)n {
    self.waiting = -1;
    ajustes_save();
    ui_focus_game();
}
- (void)defaults:(id)s { ajustes_default_keys(); ajustes_save(); self.waiting = -1; [self refresh]; }
- (void)changed:(id)s {
    const int was = g_aj.layout;
    if (s == self.lay) g_aj.layout = (int)self.lay.indexOfSelectedItem;
    g_aj.scale3d = (int)self.res.selectedTag;
    g_aj.fast = (int)self.fast.selectedTag;
    g_aj.integer = self.integer.state == NSControlStateValueOn;
    g_aj.pause_bg = self.bg.state == NSControlStateValueOn;
    g_aj.mute = self.mute.state == NSControlStateValueOn;
    g_aj.volume = self.vol.intValue;
    if (was != g_aj.layout) display_layout_changed();
    ajustes_save();
    [self refresh];
}
static NSTextField* label(NSString* t, bool small = false) {
    NSTextField* l = small ? [NSTextField wrappingLabelWithString:t] : [NSTextField labelWithString:t];
    if (small) { l.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize]; l.textColor = NSColor.secondaryLabelColor; l.selectable = NO; }
    return l;
}
- (NSView*)page:(NSArray<NSView*>*)v {
    NSStackView* st = [NSStackView stackViewWithViews:v];
    st.orientation = NSUserInterfaceLayoutOrientationVertical;
    st.alignment = NSLayoutAttributeLeading;
    st.spacing = 12;
    NSView* page = [NSView new];                            // (pegado arriba: lo que sobre queda debajo)
    st.translatesAutoresizingMaskIntoConstraints = NO;
    [page addSubview:st];
    [NSLayoutConstraint activateConstraints:@[[st.topAnchor constraintEqualToAnchor:page.topAnchor constant:18],
        [st.leadingAnchor constraintEqualToAnchor:page.leadingAnchor constant:22],
        [st.trailingAnchor constraintLessThanOrEqualToAnchor:page.trailingAnchor constant:-22],
        [st.bottomAnchor constraintLessThanOrEqualToAnchor:page.bottomAnchor constant:-18]]];
    for (NSView* x in v) [x setContentHuggingPriority:NSLayoutPriorityRequired forOrientation:NSLayoutConstraintOrientationVertical];
    return page;
}
- (NSButton*)check:(NSString*)t { return [NSButton checkboxWithTitle:t target:self action:@selector(changed:)]; }
- (NSPopUpButton*)popup:(NSArray<NSString*>*)t tags:(const int*)tags {
    NSPopUpButton* p = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
    for (NSUInteger i = 0; i < t.count; ++i) { [p addItemWithTitle:t[i]]; p.lastItem.tag = tags[i]; }
    p.target = self; p.action = @selector(changed:);
    return p;
}
- (void)build {
    self.cap = [NSMutableDictionary dictionary];
    self.waiting = -1;
    static const int order[NACT] = {6, 7, 5, 4, 0, 1, 10, 11, 9, 8, 3, 2, 12, 13, 14, 15, 16, 17};
    NSMutableArray* rows = [NSMutableArray array];
    NSMutableArray* head = [NSMutableArray array];
    for (NSString* t in @[@"Acción", @"Tecla", @"Tecla alternativa", @"Mando"]) {
        NSTextField* l = label(t);
        l.font = [NSFont boldSystemFontOfSize:NSFont.systemFontSize];
        [head addObject:l];
    }
    [rows addObject:head];
    for (int i : order) {
        NSMutableArray* r = [NSMutableArray arrayWithObject:label(@(kActionName[i]))];
        for (int c = 0; c < 3; ++c) {
            NSButton* b = [NSButton buttonWithTitle:@"" target:self action:@selector(capture:)];
            b.tag = i * 3 + c;
            b.controlSize = NSControlSizeSmall;
            b.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
            b.refusesFirstResponder = YES;
            [b setAccessibilityLabel:[NSString stringWithFormat:@"%s, %@", kActionName[i], @[@"tecla", @"tecla alternativa", @"mando"][c]]];
            [b.widthAnchor constraintEqualToConstant:132].active = YES;
            self.cap[@(b.tag)] = b;
            [r addObject:b];
        }
        [rows addObject:r];
    }
    NSGridView* g = [NSGridView gridViewWithViews:rows];
    g.rowSpacing = 4; g.columnSpacing = 10;
    g.rowAlignment = NSGridRowAlignmentFirstBaseline;
    [g rowAtIndex:13].topPadding = 10;
    self.hint = label(@"", true);
    self.padLabel = label(@"", true);
    NSButton* def = [NSButton buttonWithTitle:@"Restaurar controles originales" target:self action:@selector(defaults:)];

    static const int lt[] = {0, 1, 2, 3}, rt[] = {0, 1, 2, 3, 4, 6}, ft[] = {2, 3, 4, 8, 0};
    self.lay = [self popup:@[@(kLayout[0]), @(kLayout[1]), @(kLayout[2]), @(kLayout[3])] tags:lt];
    self.res = [self popup:@[@"Según la ventana", @"Original de la DS", @"2×", @"3×", @"4×", @"6×"] tags:rt];
    self.fast = [self popup:@[@"2×", @"3×", @"4×", @"8×", @"Sin límite"] tags:ft];
    self.integer = [self check:@"Ampliar solo a múltiplos exactos (píxeles iguales)"];
    self.bg = [self check:@"Pausar al cambiar a otra app"];
    self.mute = [self check:@"Silenciar"];
    self.vol = [NSSlider sliderWithValue:100 minValue:0 maxValue:100 target:self action:@selector(changed:)];
    [self.vol.widthAnchor constraintEqualToConstant:240].active = YES;
    self.volText = label(@"");
    NSGridView* gp = [NSGridView gridViewWithViews:@[@[label(@"Pantallas:"), self.lay], @[label(@"Resolución 3D:"), self.res],
                                                     @[NSGridCell.emptyContentView, self.integer]]];
    NSGridView* gs = [NSGridView gridViewWithViews:@[@[label(@"Volumen:"), self.vol, self.volText], @[NSGridCell.emptyContentView, self.mute]]];
    NSGridView* gj = [NSGridView gridViewWithViews:@[@[label(@"Avance rápido:"), self.fast], @[NSGridCell.emptyContentView, self.bg]]];
    for (NSGridView* x in @[gp, gs, gj]) {
        x.rowSpacing = 12;
        [x columnAtIndex:0].xPlacement = NSGridCellPlacementTrailing;
        x.rowAlignment = NSGridRowAlignmentFirstBaseline;
    }
    self.upVer = label([NSString stringWithFormat:@"Tienes la versión %@.", act_version()]);
    self.upVer.font = [NSFont boldSystemFontOfSize:NSFont.systemFontSize];
    self.upText = [NSTextField wrappingLabelWithString:@""];
    self.upNotes = label(@"", true);
    for (NSTextField* t in @[self.upText, self.upNotes]) [t.widthAnchor constraintEqualToConstant:440].active = YES;
    [self.upText.heightAnchor constraintGreaterThanOrEqualToConstant:34].active = YES;
    self.upLink = [NSTextField textFieldWithString:act_link()];
    self.upLink.placeholderString = @"https://…";
    [self.upLink setAccessibilityLabel:@"Enlace de actualizaciones"];
    [self.upLink.widthAnchor constraintEqualToConstant:440].active = YES;
    self.upCheck = [NSButton buttonWithTitle:@"Buscar ahora" target:self action:@selector(upCheckNow:)];
    self.upGo = [NSButton buttonWithTitle:@"Actualizar" target:self action:@selector(upInstall:)];
    self.upAuto = [NSButton checkboxWithTitle:@"Buscar al abrir el juego" target:self action:@selector(upAutoChanged:)];
    self.upAuto.state = act_auto();
    self.upSpin = [NSProgressIndicator new];
    self.upSpin.style = NSProgressIndicatorStyleSpinning; self.upSpin.controlSize = NSControlSizeSmall; self.upSpin.displayedWhenStopped = NO;
    NSStackView* upRow = [NSStackView stackViewWithViews:@[self.upCheck, self.upGo, self.upSpin]];
    [self refreshUp];
    __weak Ctl* weak = self;
    g_act_changed = ^{ [weak refreshUp]; };
    [self refresh];                                         // (los textos, antes de medir)
    NSTabViewController* tv = [NSTabViewController new];
    tv.tabStyle = NSTabViewControllerTabStyleToolbar;
    NSArray* pages = @[@[@"Controles", @"gamecontroller", [self page:@[g, self.hint, self.padLabel, def]]],
                       @[@"Pantalla", @"rectangle.split.1x2", [self page:@[gp]]], @[@"Sonido", @"speaker.wave.2", [self page:@[gs]]],
                       @[@"Juego", @"gearshape", [self page:@[gj]]],
                       @[@"Actualizaciones", @"arrow.down.circle", [self page:@[self.upVer, self.upText, upRow, self.upNotes, label(@"Enlace de actualizaciones:"), self.upLink, self.upAuto]]]];
    for (NSArray* p in pages) {
        NSViewController* vc = [NSViewController new];
        vc.view = p[2];
        vc.title = p[0];
        [vc.view layoutSubtreeIfNeeded];
        vc.preferredContentSize = NSMakeSize(MAX(vc.view.fittingSize.width, 420), vc.view.fittingSize.height);
        NSTabViewItem* it = [NSTabViewItem tabViewItemWithViewController:vc];
        it.label = p[0];
        it.image = [NSImage imageWithSystemSymbolName:p[1] accessibilityDescription:p[0]];
        [tv addTabViewItem:it];
    }
    self.tabs = tv;
    self.win = [NSWindow windowWithContentViewController:tv];
    self.win.styleMask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable;
    self.win.toolbarStyle = NSWindowToolbarStylePreference;
    self.win.releasedWhenClosed = NO;
    self.win.delegate = self;
    [self.win center];
    [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown | NSEventMaskFlagsChanged handler:^NSEvent*(NSEvent* e) { return [self key:e]; }];
}
- (void)settings:(id)s {
    if (!self.win) [self build];
    if (SDL_GetWindowFlags(g_win) & SDL_WINDOW_FULLSCREEN) display_toggle_full();
    [self refresh];
    [self.win makeKeyAndOrderFront:nil];
}

// ---- las órdenes de los menús ----
- (void)about:(id)s {
    [NSApp orderFrontStandardAboutPanelWithOptions:@{NSAboutPanelOptionCredits: [[NSAttributedString alloc]
        initWithString:@"Programa libre (GPL-3.0). No incluye ningún juego.\nNo tiene relación con Nintendo ni con The Pokémon Company, ni su aprobación.\nUsa nds-nx y melonDS (GPL-3.0), ndskit (MIT), libslirp (BSD), SDL (zlib) y Zig (MIT)."
            attributes:@{NSFontAttributeName: [NSFont systemFontOfSize:11], NSForegroundColorAttributeName: NSColor.labelColor}]}];
}
- (void)pause:(id)s { g_app.paused = !g_app.paused; }
- (void)fastlock:(id)s { g_app.fastlock = !g_app.fastlock; }
- (void)shot:(id)s { g_app.shot = true; }
- (void)muteIt:(id)s { g_aj.mute = !g_aj.mute; ajustes_save(); [self refresh]; }
- (void)full:(id)s { display_toggle_full(); }
- (void)zoom:(NSMenuItem*)m { display_zoom((int)m.tag); }
- (void)layout:(NSMenuItem*)m { g_aj.layout = (int)m.tag; display_layout_changed(); ajustes_save(); [self refresh]; }
- (void)folder:(id)s { [NSWorkspace.sharedWorkspace openURL:[NSURL fileURLWithPath:S(g_dir)]]; }
- (void)shots:(id)s {
    NSString* p = [NSHomeDirectory() stringByAppendingPathComponent:@"Pictures/Bisagra"];
    [NSFileManager.defaultManager createDirectoryAtPath:p withIntermediateDirectories:YES attributes:nil error:nil];
    [NSWorkspace.sharedWorkspace openURL:[NSURL fileURLWithPath:p]];
}
- (void)say:(NSString*)t with:(NSString*)x { NSAlert* a = [NSAlert new]; a.messageText = t; a.informativeText = x; [a runModal]; }
- (bool)idle {
    if (!cart_busy()) return true;
    [self say:@"El juego está guardando" with:@"Espera a que termine y vuelve a intentarlo."];
    return false;
}
- (void)trade:(id)s {
    if (SDL_GetWindowFlags(g_win) & SDL_WINDOW_FULLSCREEN) display_toggle_full();
    ui_open_trade();
}
- (void)restart:(id)s {
    if ([self idle] && ui_confirm("¿Reiniciar el juego?", "Se perderá lo que no hayas guardado en el juego.", "Reiniciar")) ui_restart();
}
- (void)exportSave:(id)s {
    if (![self idle]) return;
    NSString* src = [S(g_dir) stringByAppendingPathComponent:@"partida.sav"];
    if (![NSFileManager.defaultManager fileExistsAtPath:src]) { [self say:@"Aún no hay partida" with:@"Guarda primero desde el menú del juego."]; return; }
    NSSavePanel* p = [NSSavePanel savePanel];
    p.nameFieldStringValue = @"Bisagra.sav";
    if ([p runModal] != NSModalResponseOK) return;
    NSError* e = nil;
    NSData* d = [NSData dataWithContentsOfFile:src options:0 error:&e];
    if (!d || ![d writeToURL:p.URL options:NSDataWritingAtomic error:&e]) [self say:@"No se ha podido exportar" with:e.localizedDescription];
}
- (void)take:(NSString*)file {
    if (![self idle] || !ui_confirm("¿Sustituir la partida actual?", "El juego se reiniciará con la partida elegida. La actual queda en las copias de seguridad.", "Sustituir")) return;
    std::string why;
    if (partida_import(file.fileSystemRepresentation, why)) ui_restart();
    else [self say:@"No se ha podido usar esa partida" with:S(why)];
}
- (void)importSave:(id)s {
    NSOpenPanel* p = [NSOpenPanel openPanel];
    p.message = @"Elige una partida (.sav) de Bisagra";
    p.allowedContentTypes = @[[UTType typeWithFilenameExtension:@"sav"]];
    if ([p runModal] == NSModalResponseOK) [self take:p.URL.path];
}
- (void)restore:(NSMenuItem*)m { [self take:m.representedObject]; }
- (void)menuNeedsUpdate:(NSMenu*)m {
    [m removeAllItems];
    for (const std::string& p : partida_backups()) {
        NSMenuItem* i = [m addItemWithTitle:S(p).lastPathComponent.stringByDeletingPathExtension action:@selector(restore:) keyEquivalent:@""];
        i.target = self;
        i.representedObject = S(p);
    }
    if (!m.numberOfItems) [m addItemWithTitle:@"Todavía no hay copias" action:nil keyEquivalent:@""];
}
- (BOOL)validateMenuItem:(NSMenuItem*)m {
    if (m.action == @selector(pause:)) m.state = g_app.paused;
    if (m.action == @selector(fastlock:)) m.state = g_app.fastlock;
    if (m.action == @selector(muteIt:)) m.state = g_aj.mute;
    if (m.action == @selector(layout:)) m.state = m.tag == g_aj.layout;
    if (m.action == @selector(full:)) m.title = SDL_GetWindowFlags(g_win) & SDL_WINDOW_FULLSCREEN ? @"Salir de pantalla completa" : @"Pantalla completa";
    // con un intercambio abierto, la partida no se toca por otro lado
    if (m.action == @selector(restart:) || m.action == @selector(importSave:) || m.action == @selector(restore:) || m.action == @selector(updates:)) return !ui_trade_open();
    return YES;
}
- (NSMenuItem*)add:(NSMenu*)m title:(NSString*)t sel:(SEL)a key:(NSString*)k {
    NSMenuItem* i = [m addItemWithTitle:t action:a keyEquivalent:k];
    i.target = self;
    return i;
}
- (void)menus {
    NSMenu* bar = [NSMenu new];
    NSMenu* (^sub)(NSString*) = ^(NSString* t) {
        NSMenuItem* i = [bar addItemWithTitle:t action:nil keyEquivalent:@""];
        i.submenu = [[NSMenu alloc] initWithTitle:t];
        return i.submenu;
    };
    NSMenu* m = sub(@"Bisagra");
    [self add:m title:@"Acerca de Bisagra" sel:@selector(about:) key:@""];
    [m addItem:NSMenuItem.separatorItem];
    [self add:m title:@"Ajustes…" sel:@selector(settings:) key:@","];
    [self add:m title:@"Buscar actualizaciones…" sel:@selector(updates:) key:@""];
    [m addItem:NSMenuItem.separatorItem];
    [m addItemWithTitle:@"Ocultar Bisagra" action:@selector(hide:) keyEquivalent:@"h"];
    [m addItemWithTitle:@"Ocultar otros" action:@selector(hideOtherApplications:) keyEquivalent:@"h"].keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagOption;
    [m addItem:NSMenuItem.separatorItem];
    [m addItemWithTitle:@"Salir de Bisagra" action:@selector(terminate:) keyEquivalent:@"q"];
    m = sub(@"Juego");
    [self add:m title:@"Pausa" sel:@selector(pause:) key:@"p"];
    [self add:m title:@"Avance rápido" sel:@selector(fastlock:) key:@"r"];
    [self add:m title:@"Silenciar" sel:@selector(muteIt:) key:@""];
    [m addItem:NSMenuItem.separatorItem];
    [self add:m title:@"Capturar pantalla" sel:@selector(shot:) key:@"s"];
    [self add:m title:@"Ver capturas" sel:@selector(shots:) key:@""];
    [m addItem:NSMenuItem.separatorItem];
    [self add:m title:@"Reiniciar juego…" sel:@selector(restart:) key:@""];
    m = sub(@"Edición");                                    // (para escribir y pegar el código de intercambio)
    [m addItemWithTitle:@"Cortar" action:@selector(cut:) keyEquivalent:@"x"];
    [m addItemWithTitle:@"Copiar" action:@selector(copy:) keyEquivalent:@"c"];
    [m addItemWithTitle:@"Pegar" action:@selector(paste:) keyEquivalent:@"v"];
    [m addItemWithTitle:@"Seleccionar todo" action:@selector(selectAll:) keyEquivalent:@"a"];
    m = sub(@"Partida");
    [self add:m title:@"Intercambiar Pokémon…" sel:@selector(trade:) key:@"i"];
    [m addItem:NSMenuItem.separatorItem];
    [self add:m title:@"Importar partida…" sel:@selector(importSave:) key:@"o"];
    [self add:m title:@"Exportar partida…" sel:@selector(exportSave:) key:@"e"];
    NSMenuItem* r = [m addItemWithTitle:@"Restaurar copia de seguridad" action:nil keyEquivalent:@""];
    r.submenu = [NSMenu new];
    r.submenu.delegate = self;
    [m addItem:NSMenuItem.separatorItem];
    [self add:m title:@"Abrir la carpeta de la partida" sel:@selector(folder:) key:@""];
    m = sub(@"Ver");
    for (int i = 0; i < NLAY; ++i) [self add:m title:@(kLayout[i]) sel:@selector(layout:) key:@""].tag = i;
    [m addItem:NSMenuItem.separatorItem];
    for (int i = 1; i <= 3; ++i) [self add:m title:[NSString stringWithFormat:@"Tamaño %d×", i] sel:@selector(zoom:) key:[NSString stringWithFormat:@"%d", i]].tag = i;
    [m addItem:NSMenuItem.separatorItem];
    [self add:m title:@"Pantalla completa" sel:@selector(full:) key:@"f"];
    m = sub(@"Ventana");
    [m addItemWithTitle:@"Minimizar" action:@selector(performMiniaturize:) keyEquivalent:@"m"];
    [m addItemWithTitle:@"Cerrar" action:@selector(performClose:) keyEquivalent:@"w"];
    NSApp.windowsMenu = m;
    NSApp.mainMenu = bar;
}
@end

void ui_init(SDL_Window* w) {
    g_win = w;
    g_ctl = [Ctl new];
    g_ctl.waiting = -1;
    [g_ctl menus];
    // (reabierta por ella misma, macOS no siempre la pone delante; la que se cierra se lo cede en ui_restart)
    [NSApp activateIgnoringOtherApps:YES];
}
void ui_open_settings() { [g_ctl settings:nil]; }
void ui_open_updates() { [g_ctl updates:nil]; }
bool ui_settings_open() { return g_ctl.win.visible && !g_ctl.win.miniaturized; }
bool ui_active() { return NSApp.active; }
bool ui_window_open() { return ui_settings_open() || ui_trade_open(); }
void ui_focus_game() {                                      // el teclado vuelve al juego
    dispatch_async(dispatch_get_main_queue(), ^{
        [(__bridge NSWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(g_win), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr) makeKeyAndOrderFront:nil];
    });
}
bool ui_capturing_pad() { return ui_settings_open() && g_ctl.waiting >= 0 && g_ctl.waiting % 3 == 2; }
void ui_pad_event(int code) {
    if (!ui_capturing_pad()) return;
    ajustes_bind_pad(g_ctl.waiting / 3, code);
    g_ctl.waiting = -1;
    [g_ctl refresh];
}
void ui_refresh() { [g_ctl refresh]; }
bool ui_command_key() { return SDL_GetModState() & SDL_KMOD_GUI; }
std::string ui_shots_dir() { return std::string(SDL_getenv("HOME")) + "/Pictures/Bisagra"; }
void ui_fullscreen(bool) {}
bool ui_confirm(const char* t, const char* x, const char* yes) {
    NSAlert* a = [NSAlert new];
    a.messageText = @(t);
    a.informativeText = @(x);
    [a addButtonWithTitle:@(yes)];
    [a addButtonWithTitle:@"Cancelar"];
    return [a runModal] == NSAlertFirstButtonReturn;
}
static bool g_restarting;
bool ui_restarting() { return g_restarting; }
void ui_restart() {
    g_restarting = true;                                    // el juego no avanza más: no toca la partida
    ajustes_save();
    NSWorkspaceOpenConfiguration* c = [NSWorkspaceOpenConfiguration configuration];
    c.createsNewApplicationInstance = YES;
    c.environment = NSProcessInfo.processInfo.environment;
    [NSWorkspace.sharedWorkspace openApplicationAtURL:NSBundle.mainBundle.bundleURL configuration:c completionHandler:^(NSRunningApplication* r, NSError* e) {
        if (r) {
            dispatch_async(dispatch_get_main_queue(), ^{
                [NSApp yieldActivationToApplication:r];
                [r activateFromApplication:NSRunningApplication.currentApplication options:NSApplicationActivateAllWindows];
                dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 400 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ _Exit(0); });   // (la partida ya está en el disco)
            });
            return;
        }
        dispatch_async(dispatch_get_main_queue(), ^{ g_restarting = false; [g_ctl say:@"No se ha podido reiniciar" with:e.localizedDescription]; });
    }];
}
