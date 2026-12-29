// La ventana «Intercambiar Pokémon»: el código, mis cajas, las dos ofertas y el acuerdo. El juego espera mientras está abierta.
#import <Cocoa/Cocoa.h>
#import "trato.h"
#include "ajustes.h"
#include <CommonCrypto/CommonDigest.h>
#include <SDL3/SDL.h>
const std::vector<uint8_t>& cart_rom();
bool cart_busy();

static NSString* S(const std::string& s) { return [NSString stringWithUTF8String:s.c_str()] ?: @"?"; }
static NSImage* icon(const PkInfo& i) {
    std::vector<uint8_t> px = pk_icon(i.species, i.form, i.egg);
    NSBitmapImageRep* r = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr pixelsWide:32 pixelsHigh:32 bitsPerSample:8 samplesPerPixel:4
        hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:128 bitsPerPixel:32];
    memcpy(r.bitmapData, px.data(), px.size());
    NSImage* m = [[NSImage alloc] initWithSize:NSMakeSize(32, 32)];
    [m addRepresentation:r];
    return m;
}
static NSTextField* label(NSString* s, CGFloat size, bool bold, NSColor* c) {
    NSTextField* t = [NSTextField wrappingLabelWithString:s];
    t.font = bold ? [NSFont boldSystemFontOfSize:size] : [NSFont systemFontOfSize:size];
    t.textColor = c ?: NSColor.labelColor;
    t.selectable = NO;
    return t;
}
static NSString* who(const PkInfo& i) { return i.egg ? @"un huevo" : i.nicked ? [NSString stringWithFormat:@"%@ (%@)", S(i.nick), S(i.name)] : S(i.name); }

// ---- una caja: 6 x 5 huecos ----
@interface Cell : NSAccessibilityElement
@property(copy) void (^press)(void);
@end
@implementation Cell
- (BOOL)accessibilityPerformPress { if (self.press) self.press(); return YES; }
@end
@interface BoxView : NSView
@property(copy) void (^picked)(int);
@property(nonatomic) int sel;
@property(nonatomic) bool enabled;
- (void)show:(const Save*)s box:(int)b;
@end
@implementation BoxView { NSImage* _im[BOXSIZE]; NSString* _names[BOXSIZE]; }
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)isAccessibilityElement { return YES; }
- (NSAccessibilityRole)accessibilityRole { return NSAccessibilityGroupRole; }
- (NSString*)accessibilityLabel { return @"Caja"; }
- (NSSize)intrinsicContentSize { return NSMakeSize(6 * 46, 5 * 42); }
- (void)setSel:(int)s { _sel = s; self.needsDisplay = YES; }
- (void)setEnabled:(bool)e { _enabled = e; self.needsDisplay = YES; }
- (NSRect)cell:(int)i { return NSMakeRect(i % 6 * 46, i / 6 * 42, 46, 42); }
- (void)show:(const Save*)s box:(int)b {
    NSMutableArray* kids = [NSMutableArray new];
    for (int i = 0; i < BOXSIZE; ++i) {
        PkInfo p;
        const bool ok = pk_info(s->get(b, i), p);
        _im[i] = ok ? icon(p) : nil;
        _names[i] = ok ? [NSString stringWithFormat:@"%@, nivel %d", who(p), p.level] : nil;
        if (!ok) continue;
        Cell* e = [Cell new];
        e.accessibilityRole = NSAccessibilityButtonRole;
        e.accessibilityLabel = _names[i];
        e.accessibilityParent = self;
        __weak BoxView* w = self;
        e.press = ^{ [w choose:i]; };
        e.accessibilityFrameInParentSpace = [self cell:i];
        [kids addObject:e];
    }
    self.accessibilityChildren = kids;
    [self removeAllToolTips];
    for (int i = 0; i < BOXSIZE; ++i) if (_names[i]) [self addToolTipRect:[self cell:i] owner:_names[i] userData:nil];
    self.sel = -1;
}
- (void)drawRect:(NSRect)d {
    [[NSColor.systemGreenColor colorWithAlphaComponent:0.16] setFill];
    [[NSBezierPath bezierPathWithRoundedRect:self.bounds xRadius:8 yRadius:8] fill];
    NSGraphicsContext.currentContext.imageInterpolation = NSImageInterpolationNone;
    for (int i = 0; i < BOXSIZE; ++i) {
        const NSRect c = [self cell:i];
        if (i == _sel) {
            [[NSColor.controlAccentColor colorWithAlphaComponent:0.45] setFill];
            [[NSBezierPath bezierPathWithRoundedRect:NSInsetRect(c, 2, 2) xRadius:6 yRadius:6] fill];
        }
        [_im[i] drawInRect:NSMakeRect(NSMidX(c) - 16, NSMidY(c) - 16, 32, 32) fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:_enabled ? 1 : 0.45 respectFlipped:YES hints:nil];
    }
}
- (void)choose:(int)i { if (_enabled && i >= 0 && i < BOXSIZE && _im[i]) { self.sel = i; if (self.picked) self.picked(i); } }
- (void)mouseDown:(NSEvent*)e {
    [self.window makeFirstResponder:self];
    const NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (NSPointInRect(p, self.bounds)) [self choose:(int)(p.y / 42) * 6 + (int)(p.x / 46)];
}
@end

// ---- la ficha de un Pokémon ----
@interface Card : NSStackView
- (instancetype)initWithTitle:(NSString*)t;
- (void)show:(const Pk*)k empty:(NSString*)why;
@end
@implementation Card { NSImageView* _pic; NSTextField *_name, *_text; }
- (instancetype)initWithTitle:(NSString*)t {
    self = [super init];
    self.orientation = NSUserInterfaceLayoutOrientationVertical;
    self.alignment = NSLayoutAttributeLeading;
    self.spacing = 6;
    self.edgeInsets = NSEdgeInsetsMake(10, 12, 10, 12);
    self.wantsLayer = YES;
    self.layer.cornerRadius = 8;
    self.layer.backgroundColor = [NSColor.grayColor colorWithAlphaComponent:0.14].CGColor;
    _pic = [NSImageView new];
    _pic.imageScaling = NSImageScaleProportionallyUpOrDown;
    _name = label(@"", 14, true, nil);
    _text = label(@"", 11, false, NSColor.secondaryLabelColor);
    for (NSView* v in @[label(t, 11, true, NSColor.secondaryLabelColor), _pic, _name, _text]) [self addArrangedSubview:v];
    [NSLayoutConstraint activateConstraints:@[[_pic.widthAnchor constraintEqualToConstant:64], [_pic.heightAnchor constraintEqualToConstant:64],
        [self.widthAnchor constraintEqualToConstant:200], [self.heightAnchor constraintGreaterThanOrEqualToConstant:270], [_text.widthAnchor constraintEqualToConstant:176], [_name.widthAnchor constraintEqualToConstant:176]]];
    [self addArrangedSubview:[NSView new]];
    return self;
}
- (void)show:(const Pk*)k empty:(NSString*)why {
    PkInfo i;
    if (!k || !pk_info(*k, i)) { _pic.image = nil; _name.stringValue = @""; _text.stringValue = why; return; }
    _pic.image = icon(i);
    _pic.image.size = NSMakeSize(64, 64);
    if (i.egg) { _name.stringValue = @"Huevo"; _text.stringValue = @"No se sabe qué saldrá de él."; return; }
    _name.stringValue = [NSString stringWithFormat:@"%@%@%@", S(i.name), i.gender == 0 ? @" ♂" : i.gender == 1 ? @" ♀" : @"", i.shiny ? @" ★" : @""];
    NSMutableString* t = [NSMutableString new];
    if (i.nicked) [t appendFormat:@"«%@»\n", S(i.nick)];
    [t appendFormat:@"Nivel %d · %@\nHabilidad: %@\nObjeto: %@\nEO: %@\n", i.level, S(nature_name(i.nature)), S(ability_name(i.ability)), S(item_name(i.item)), S(i.ot)];
    for (int m : i.moves) if (m) [t appendFormat:@"\n· %@", S(move_name(m))];
    _text.stringValue = t;
}
@end

@interface Inter : NSObject <NSWindowDelegate>
@property NSWindow* win;
@property Trato* trato;
@end
@implementation Inter {
    Save _save;
    bool _saveOk, _busy, _done;
    NSString* _why;
    NSStackView *_entry, *_room;
    NSTextField *_field, *_code, *_status, *_note;
    NSButton *_create, *_join, *_copy, *_offer, *_accept, *_later;
    NSPopUpButton* _boxes;
    BoxView* _box;
    Card *_give, *_get;
    NSProgressIndicator* _spin;
    int _shownN;                                    // para no dejar aceptar justo tras un cambio de la otra oferta
    NSDate* _changedAt;
    NSString* _lastPair;
}
- (NSButton*)button:(NSString*)t sel:(SEL)a {
    return [NSButton buttonWithTitle:t target:self action:a];
}
static NSStackView* stack(bool vertical, CGFloat gap, NSArray<NSView*>* v) {
    NSStackView* s = [NSStackView stackViewWithViews:v];
    s.orientation = vertical ? NSUserInterfaceLayoutOrientationVertical : NSUserInterfaceLayoutOrientationHorizontal;
    s.alignment = vertical ? NSLayoutAttributeLeading : NSLayoutAttributeCenterY;
    s.spacing = gap;
    return s;
}
- (void)build {
    _create = [self button:@"Crear un código" sel:@selector(create:)];
    _join = [self button:@"Unirse" sel:@selector(join:)];
    _field = [NSTextField textFieldWithString:@""];
    _field.placeholderString = @"XXXXX-XXXXX";
    _field.font = [NSFont monospacedSystemFontOfSize:15 weight:NSFontWeightMedium];
    _field.target = self;
    _field.action = @selector(join:);
    _field.accessibilityLabel = @"Código de intercambio";
    [_field.widthAnchor constraintEqualToConstant:150].active = YES;
    NSBox* line = [NSBox new];
    line.boxType = NSBoxSeparator;
    NSTextField* tip = label(@"Usa la partida guardada en disco: guarda antes en el juego, porque al terminar se reinicia y se pierde lo que no hayas guardado. Los Pokémon tienen que estar en las cajas del PC. Todos necesitáis la misma versión del juego.", 11, false, NSColor.secondaryLabelColor);
    [tip.widthAnchor constraintEqualToConstant:460].active = YES;
    _entry = stack(true, 12, @[label(@"Empieza tú", 14, true, nil), label(@"Crea un código y pásaselo a la otra persona.", 12, false, nil), _create, line,
        label(@"O únete a alguien", 14, true, nil), label(@"Escribe el código que te haya pasado.", 12, false, nil), stack(false, 8, @[_field, _join]), tip]);
    [line.widthAnchor constraintEqualToConstant:460].active = YES;

    _code = label(@"", 20, true, nil);
    _code.font = [NSFont monospacedSystemFontOfSize:20 weight:NSFontWeightSemibold];
    _code.selectable = YES;
    _copy = [self button:@"Copiar" sel:@selector(copyCode:)];
    _boxes = [NSPopUpButton new];
    _boxes.target = self;
    _boxes.action = @selector(turn:);
    _boxes.accessibilityLabel = @"Caja";
    _box = [BoxView new];
    __weak Inter* w = self;
    _box.picked = ^(int i) { [w refresh]; };
    _offer = [self button:@"Ofrecer este Pokémon" sel:@selector(offer:)];
    _give = [[Card alloc] initWithTitle:@"TÚ DAS"];
    _get = [[Card alloc] initWithTitle:@"RECIBES"];
    NSStackView* cols = stack(false, 14, @[stack(true, 8, @[_boxes, _box, _offer]), _give, _get]);
    cols.alignment = NSLayoutAttributeTop;
    _accept = [self button:@"Aceptar el intercambio" sel:@selector(accept:)];
    _later = [self button:@"Olvidar este intercambio…" sel:@selector(forget:)];
    _spin = [NSProgressIndicator new];
    _spin.style = NSProgressIndicatorStyleSpinning;
    _spin.controlSize = NSControlSizeSmall;
    _spin.displayedWhenStopped = NO;
    _status = label(@"", 12, false, nil);
    [_status.widthAnchor constraintEqualToConstant:420].active = YES;
    _room = stack(true, 14, @[stack(false, 10, @[label(@"Código:", 13, false, nil), _code, _copy]), cols, stack(false, 10, @[_spin, _status]), stack(false, 10, @[_accept, _later])]);

    _note = label(@"", 12, false, NSColor.systemRedColor);
    [_note.widthAnchor constraintEqualToConstant:460].active = YES;
    NSStackView* all = stack(true, 12, @[_entry, _room, _note]);
    all.edgeInsets = NSEdgeInsetsMake(20, 20, 20, 20);
    for (NSView* v in @[_entry, _room]) [all.trailingAnchor constraintGreaterThanOrEqualToAnchor:v.trailingAnchor constant:20].active = YES;
    [_room.widthAnchor constraintGreaterThanOrEqualToAnchor:cols.widthAnchor].active = YES;
    NSViewController* vc = [NSViewController new];
    vc.view = all;
    self.win = [NSWindow windowWithContentViewController:vc];
    self.win.title = @"Intercambiar Pokémon";
    self.win.styleMask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable;
    self.win.releasedWhenClosed = NO;
    self.win.delegate = self;
    [NSTimer scheduledTimerWithTimeInterval:1 repeats:YES block:^(NSTimer* t) { Inter* s = w; if (s && s.win.visible && s->_changedAt) [s refresh]; }];
}
- (NSString*)game {                                 // la versión del juego: los números de especie, objeto... han de ser los mismos
    const auto& r = cart_rom();
    uint8_t h[32];
    CC_SHA256(r.data(), (CC_LONG)std::min<size_t>(r.size(), 4 << 20), h);
    NSMutableString* s = [NSMutableString new];
    for (int i = 0; i < 8; ++i) [s appendFormat:@"%02x", h[i]];
    return s;
}
- (NSString*)path { return [S(g_dir) stringByAppendingPathComponent:@"partida.sav"]; }
- (void)open:(Trato*)pending {
    if (!self.win) [self build];
    if (self.win.visible) { [self.win makeKeyAndOrderFront:nil]; return; }
    std::string why;
    _done = false; _busy = false;
    _note.stringValue = @"";
    _saveOk = cajas_init(cart_rom());
    if (!_saveOk) why = "Esta versión del juego no permite intercambios desde la aplicación.";
    else _saveOk = _save.load(self.path.fileSystemRepresentation, why);
    _why = S(why);
    [_boxes removeAllItems];
    if (_saveOk) {
        int first = -1;
        for (int b = 0; b < NBOX; ++b) {
            int n = 0;
            PkInfo p;
            for (int i = 0; i < BOXSIZE; ++i) n += pk_info(_save.get(b, i), p);
            if (n && first < 0) first = b;
            [_boxes.menu addItemWithTitle:[NSString stringWithFormat:@"%@ (%d)", S(_save.box_name(b)), n] action:nil keyEquivalent:@""];
        }
        if (first < 0) { _saveOk = false; _why = @"No tienes ningún Pokémon en las cajas. Deja en el PC el que quieras cambiar, guarda en el juego y vuelve."; }
        else { [_boxes selectItemAtIndex:first]; [_box show:&_save box:first]; }
    }
    self.trato = nil;
    if (pending) [self take:pending];
    [self refresh];
    [self.win center];
    [self.win makeKeyAndOrderFront:nil];
    if (!pending) [self.win makeFirstResponder:_field];
}
- (void)take:(Trato*)t {
    self.trato = t;
    _lastPair = nil;
    __weak Inter* w = self;
    t.changed = ^{ [w moved]; };
    [t start];
    [self refresh];
}
- (void)begin:(NSString*)code {
    _note.stringValue = @"";
    [self take:[[Trato alloc] initWithCode:code name:S(_save.trainer()) game:self.game dir:S(g_dir)]];
}
- (void)create:(id)s { [self begin:[Trato newCode]]; [self copyCode:nil]; }
- (void)join:(id)s {
    if (!_saveOk || self.trato) return;
    NSString* c = [Trato cleanCode:_field.stringValue];
    if (!c) { _note.stringValue = _field.stringValue.length ? @"Ese código no es válido: son 10 letras y números." : @""; [self refresh]; return; }
    [self begin:c];
}
- (void)copyCode:(id)s {
    [NSPasteboard.generalPasteboard clearContents];
    [NSPasteboard.generalPasteboard setString:self.trato.code forType:NSPasteboardTypeString];
}
- (void)turn:(id)s { [_box show:&_save box:(int)_boxes.indexOfSelectedItem]; [self refresh]; }
- (void)offer:(id)s {
    if (_box.sel < 0) return;
    const Pk k = _save.get((int)_boxes.indexOfSelectedItem, _box.sel);
    std::string why;
    if (!pk_tradable(k, why)) { _note.stringValue = [@"No se puede ofrecer. " stringByAppendingString:S(why)]; [self refresh]; return; }
    _note.stringValue = @"";
    [self.trato offer:k];
}
- (void)accept:(id)s {
    NSString* pair = self.trato.pair;
    if (!pair) return;
    PkInfo a, b;
    pk_info(*self.trato.mine, a);
    pk_info(*self.trato.theirs, b);
    NSString* x = [NSString stringWithFormat:@"Das %@, nivel %d, y recibes %@, nivel %d.\n\nCuando los dos aceptéis, el juego se reiniciará con el Pokémon nuevo en la caja. Una vez que aceptes, no podrás echarte atrás salvo que la otra persona cambie su oferta, se vaya o tarde más de 10 minutos.", who(a), a.level, who(b), b.level];
    if (!ui_confirm("¿Aceptar el intercambio?", x.UTF8String, "Aceptar")) return;
    if (![self.trato accept:pair]) _note.stringValue = @"La oferta ha cambiado mientras decidías. Revísala y vuelve a aceptar.";
    [self refresh];
}
- (void)forget:(id)s {
    if (!ui_confirm("¿Olvidar este intercambio?", "Ya habías aceptado. Si la otra persona también aceptó, ella tendrá tu Pokémon y tú no recibirás el suyo. Es mejor esperar a tener conexión.", "Olvidarlo")) return;
    [self.trato drop];
    [self.trato settled];
    self.trato = nil;
    [self.win close];
}
- (void)moved {                                     // algo ha cambiado en el trato
    if (![self.trato.pair isEqual:_lastPair]) { _lastPair = self.trato.pair; _changedAt = NSDate.date; }
    [self refresh];
    if (self.trato.fase == TratoHecho && !_done) {
        _done = true;
        dispatch_async(dispatch_get_main_queue(), ^{ [self commit]; });
    }
}
- (void)commit {                                    // los dos han aceptado: a la partida
    std::string why, evolved;
    Save s;
    int b = 0, i = 0;
    const Pk mine = *self.trato.mine, got = pk_received(*self.trato.theirs, mine, evolved);
    NSString* bad = nil;
    if (!s.load(self.path.fileSystemRepresentation, why)) bad = S(why);
    else if (s.find(mine, b, i)) {
        partida_backup();
        s.put(b, i, got);
        if (!s.write(self.path.fileSystemRepresentation)) bad = @"No se ha podido escribir la partida.";
    } else if (!s.find(got, b, i)) bad = @"El Pokémon que ofreciste ya no está en la caja.";      // (si está el nuevo, ya se hizo)
    NSAlert* a = [NSAlert new];
    if (bad) {
        a.messageText = @"El intercambio se ha acordado, pero no se ha podido guardar";
        a.informativeText = [bad stringByAppendingString:@"\n\nSe volverá a intentar la próxima vez que abras la aplicación."];
        [a runModal];
        [self.trato drop];
        self.trato = nil;
        [self.win close];
        return;
    }
    [self.trato settled];
    [self.trato drop];
    PkInfo p;
    pk_info(got, p);
    a.messageText = [NSString stringWithFormat:@"¡Has recibido %@!", who(p)];
    a.informativeText = [NSString stringWithFormat:@"%@Está en «%@», en el hueco del que has dado. El juego se reiniciará ahora.",
        evolved.empty() ? @"" : [NSString stringWithFormat:@"Ha evolucionado a %@ con el intercambio. ", S(evolved)], S(s.box_name(b))];
    a.icon = icon(p);
    [a addButtonWithTitle:@"Volver al juego"];
    [a runModal];
    ui_restart();
}
- (void)refresh {
    Trato* t = self.trato;
    const TratoFase f = t.fase;
    const bool open = t && f != TratoFin;
    _entry.hidden = t != nil;
    _room.hidden = t == nil;
    _create.enabled = _join.enabled = _field.enabled = _saveOk;
    if (!t) { if (!_saveOk) _note.stringValue = _why ?: @""; [self fit]; return; }
    _code.stringValue = t.code;
    _copy.hidden = f != TratoBusca;
    const bool choosing = open && (f == TratoBusca || f == TratoJuntos);
    _boxes.enabled = _box.enabled = choosing;
    Pk k;
    const bool has = _saveOk && _box.sel >= 0;
    if (has) k = _save.get((int)_boxes.indexOfSelectedItem, _box.sel);
    const bool same = has && t.mine && *t.mine == k;
    _offer.enabled = choosing && has && !same;
    [_give show:choosing && has ? &k : t.mine empty:@"Elige un Pokémon de tus cajas."];
    [_get show:t.theirs empty:t.peerName ? @"Todavía no ha ofrecido nada." : @""];
    const double wait = _changedAt ? 2 + _changedAt.timeIntervalSinceNow : 0;
    if (wait <= 0) _changedAt = nil;
    _accept.enabled = f == TratoJuntos && t.pair && (same || !has) && wait <= 0;
    _later.hidden = !(f == TratoAceptado && t.resumed && !t.online);
    NSString* peer = t.peerName.length ? t.peerName : @"la otra persona";
    const bool waiting = f == TratoBusca || f == TratoAceptado || (f == TratoJuntos && (!t.theirs || !t.online));
    if (waiting) [_spin startAnimation:nil]; else [_spin stopAnimation:nil];
    NSString* x = @"";
    if (f == TratoFin) x = t.error;
    else if (f == TratoHecho) x = @"¡Hecho! Guardando…";
    else if (!t.online) x = @"Conectando… Si tarda, comprueba tu conexión a internet.";
    else if (f == TratoBusca) x = @"Esperando a la otra persona. Pásale el código; mientras, puedes ir eligiendo.";
    else if (f == TratoAceptado) x = [NSString stringWithFormat:@"%@. Esperando a que %@ acepte (10 minutos como mucho).", t.resumed ? @"Quedó un intercambio a medias" : @"Has aceptado", peer];
    else if (!t.mine) x = [NSString stringWithFormat:@"Conectado con %@. Elige un Pokémon y ofrécelo.", peer];
    else if (!t.theirs) x = [NSString stringWithFormat:@"Has hecho tu oferta. Esperando la de %@.", peer];
    else if (has && !same) x = @"Has elegido otro Pokémon: ofrécelo, o vuelve a marcar el de antes para aceptar.";
    else x = @"Revisa los dos Pokémon. Si te parece bien, acepta.";
    _status.stringValue = x;
    [self fit];
}
- (void)fit {
    _note.hidden = !_note.stringValue.length;
    NSView* v = self.win.contentView;
    [v layoutSubtreeIfNeeded];
    const NSSize n = v.fittingSize, o = v.frame.size;
    if (fabs(n.width - o.width) > 1 || fabs(n.height - o.height) > 1) {
        const NSPoint top = NSMakePoint(NSMinX(self.win.frame), NSMaxY(self.win.frame));
        [self.win setContentSize:n];
        [self.win setFrameTopLeftPoint:top];
    }
}
- (BOOL)windowShouldClose:(NSWindow*)w {
    const TratoFase f = self.trato ? self.trato.fase : TratoFin;
    if (f == TratoHecho) return NO;
    if (f != TratoAceptado) return YES;
    NSAlert* a = [NSAlert new];
    a.messageText = @"Ya has aceptado el intercambio";
    a.informativeText = @"Hay que esperar a que la otra persona acepte, cambie su oferta o se vaya; como mucho, 10 minutos. Si sales de la aplicación, se resolverá al volver a abrirla.";
    [a runModal];
    return NO;
}
- (void)windowWillClose:(NSNotification*)n {
    [self.trato close];
    self.trato = nil;
    ui_focus_game();
}
@end

static Inter* g_inter;
void ui_open_trade() {
    if (!g_inter) g_inter = [Inter new];
    if (cart_busy()) {
        NSAlert* a = [NSAlert new];
        a.messageText = @"El juego está guardando";
        a.informativeText = @"Espera a que termine y vuelve a intentarlo.";
        [a runModal];
        return;
    }
    [g_inter open:[Trato pendingIn:S(g_dir)]];
}
void ui_resume_trade() { if ([Trato pendingIn:S(g_dir)]) ui_open_trade(); }
bool ui_trade_open() { return g_inter && (g_inter.win.visible || g_inter.win.miniaturized); }
