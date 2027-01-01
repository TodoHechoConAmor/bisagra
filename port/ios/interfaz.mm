// La interfaz del iPad: los mandos táctiles, los menús y el intercambio. Es la de Android (Mandos.java, Paneles.java y
// Cambio.java) hecha con UIKit: pinta lo que le cuenta el juego y le manda órdenes (movil/ui.cpp, movil/intercambio.cpp).
// Va en su propia ventana, encima de la de SDL, que solo tiene el dibujo.
#import "interfaz.h"
#include <cmath>
#include <functional>
void tactil_pon_vista(const float* r, int w, int h);
void tactil_mando(uint32_t k, bool lapiz, int x, int y);

static UIColor* rgb(uint32_t c, CGFloat a = 1) { return [UIColor colorWithRed:(c >> 16 & 255) / 255.0 green:(c >> 8 & 255) / 255.0 blue:(c & 255) / 255.0 alpha:a]; }
enum : uint32_t { FONDO = 0x151B2C, CAJA = 0x222B45, TEXTO = 0xEEF2FA, GRIS = 0xA9B4CC, AMBAR = 0xFFB03A, OSCURO = 0x1C243A, AZUL = 0x8CBDF2 };
void manda(NSString* que, NSString* dato) { const std::string q = que.UTF8String, d = dato.UTF8String ?: ""; en_principal([q, d] { orden(q, d); }); }
static void manda(NSString* que, NSInteger n) { manda(que, [NSString stringWithFormat:@"%ld", (long)n]); }
UIImage* icono_rgba(NSData* d) {
    if (d.length != 4096) return nil;
    CGColorSpaceRef s = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef p = CGDataProviderCreateWithCFData((__bridge CFDataRef)d);
    CGImageRef i = CGImageCreate(32, 32, 8, 32, 128, s, kCGBitmapByteOrderDefault | kCGImageAlphaLast, p, nullptr, false, kCGRenderingIntentDefault);
    UIImage* u = [UIImage imageWithCGImage:i];
    CGImageRelease(i); CGDataProviderRelease(p); CGColorSpaceRelease(s);
    return u;
}
static NSUserDefaults* aj() { return NSUserDefaults.standardUserDefaults; }
static NSInteger aj_n(NSString* k, NSInteger def) { id v = [aj() objectForKey:k]; return v ? [v integerValue] : def; }
static NSString* tx(NSDictionary* o, NSString* k) { id v = o[k]; return [v isKindOfClass:NSString.class] ? v : @""; }
static NSInteger num(NSDictionary* o, NSString* k, NSInteger def = 0) { id v = o[k]; return [v isKindOfClass:NSNumber.class] ? [v integerValue] : def; }
static BOOL si(NSDictionary* o, NSString* k) { return num(o, k) != 0; }
static NSArray* lis(NSDictionary* o, NSString* k) { id v = o[k]; return [v isKindOfClass:NSArray.class] ? v : @[]; }
static NSDictionary* obj(NSDictionary* o, NSString* k) { id v = o[k]; return [v isKindOfClass:NSDictionary.class] ? v : @{}; }

// ---- los mandos táctiles, y dónde va cada pantalla de la DS: lo uno depende de lo otro ----
enum { A, B, SELECT, START, DER, IZQ, ARR, ABA, R, L, X, Y, RAPIDO, MENU, NSITIO, NADA = -1, CRUZ = 20, LAPIZ, MUERTO };
static NSString* const kNombre[] = {@"A", @"B", @"SELECT", @"START", @"", @"", @"", @"", @"R", @"L", @"X", @"Y"};
static bool en_rombo(int b) { return b == A || b == B || b == X || b == Y; }
@interface Mandos : UIView {
    CGRect pant[2], sitio[NSITIO], cruz;
    NSMapTable<UITouch*, NSNumber*>* hace;
    uint32_t teclas;
    int px, py;
    NSInteger disposicion;
    BOOL lapiz, entera, mando, rapido, ver;
}
- (void)estado:(NSDictionary*)o;
- (void)coloca;
- (CGPoint)donde:(NSString*)que;
@end
@implementation Mandos
- (instancetype)initWithFrame:(CGRect)f {
    self = [super initWithFrame:f];
    self.multipleTouchEnabled = YES; self.opaque = NO; self.backgroundColor = nil; self.contentMode = UIViewContentModeRedraw;
    hace = [NSMapTable strongToStrongObjectsMapTable];
    disposicion = 2; ver = YES;
    return self;
}
- (void)estado:(NSDictionary*)o {
    const BOOL e = si(o, @"entera"), m = si(o, @"mando"), q = si(o, @"rapido");
    const NSInteger d = num(o, @"disposicion", 2);
    if (q != rapido) { rapido = q; [self setNeedsDisplay]; }
    if (e != entera || m != mando || d != disposicion) { entera = e; mando = m; disposicion = d; [self coloca]; }
}
- (void)layoutSubviews { [super layoutSubviews]; [self suelta]; [self coloca]; }
- (void)safeAreaInsetsDidChange { [super safeAreaInsetsDidChange]; [self coloca]; }
static CGRect centro(CGFloat cx, CGFloat cy, CGFloat w, CGFloat h) { return CGRectMake(cx - w / 2, cy - h / 2, w, h); }
- (void)rombo:(CGFloat)cx :(CGFloat)cy :(CGFloat)t {        // X arriba, A a la derecha, B abajo, Y a la izquierda
    const CGFloat d = 50 * t, o = 52 * t;
    sitio[X] = centro(cx, cy - d, o, o); sitio[A] = centro(cx + d, cy, o, o); sitio[B] = centro(cx, cy + d, o, o); sitio[Y] = centro(cx - d, cy, o, o);
}
- (void)cruceta:(CGFloat)cx :(CGFloat)cy :(CGFloat)t { cruz = centro(cx, cy, 148 * t, 148 * t); }
- (CGFloat)escala:(CGFloat)w :(CGFloat)h :(CGFloat)sw :(CGFloat)sh {
    const CGFloat px1 = self.escalaPx, s = MIN(w / sw, h / sh) * px1;       // «píxeles iguales» cuenta píxeles de la pantalla
    return (entera && s > 1 ? std::floor(s) : s) / px1;
}
- (CGFloat)escalaPx {
#if TARGET_OS_SIMULATOR
    if (std::getenv("BISAGRA_BASTO")) return 1;
#endif
    return self.window.screen.nativeScale ?: self.traitCollection.displayScale ?: 2;
}
- (void)banda:(CGFloat)z :(CGFloat)l :(CGFloat)r :(CGFloat)b :(CGFloat)t {  // los mandos, en la franja que queda debajo de las pantallas
    const CGFloat m = 14, medio = (l + r) / 2, fila = z + 8 + 20 * t, c = MIN(b - m - 78 * t, fila + 106 * t + (b - fila - 200 * t) * 0.3);
    sitio[L] = centro(l + m + 44 * t, fila, 88 * t, 40 * t); sitio[R] = centro(r - m - 44 * t, fila, 88 * t, 40 * t);
    sitio[MENU] = centro(medio - 27 * t, fila, 46 * t, 40 * t); sitio[RAPIDO] = centro(medio + 27 * t, fila, 46 * t, 40 * t);
    [self cruceta:l + m + 74 * t :c :t]; [self rombo:r - m - 76 * t :c :t];
    sitio[SELECT] = centro(medio, c + 22 * t, 70 * t, 30 * t); sitio[START] = centro(medio, c + 60 * t, 70 * t, 30 * t);
}
- (void)coloca {
    const CGFloat W = self.bounds.size.width, H = self.bounds.size.height;
    if (W <= 0 || H <= 0) return;
    const NSInteger modo = aj_n(@"mandos", 0);
    ver = modo == 1 || (modo == 0 && !mando);
    const CGFloat t = aj_n(@"tamano", 100) / 100.0, m = 14, k = self.escalaPx;
    const UIEdgeInsets g = self.safeAreaInsets;
    const CGFloat l = g.left, a = g.top, r = W - g.right, b = H - g.bottom;
    auto red = [k](CGFloat v) { return std::round(v * k) / k; };
    for (CGRect& s : sitio) s = CGRectNull;
    cruz = CGRectNull;
    const CGFloat zona = ver ? 222 * t : 0;
    if (H > W || disposicion >= 2) {                        // las pantallas arriba y los mandos debajo
        const bool pie = H > W;
        const CGFloat sw = pie ? 256 : 768, s = [self escala:r - l :b - a - zona :sw :384], x = red(l + (r - l - sw * s) / 2), libre = b - a - zona - 384 * s, y = red(a + (ver ? MIN(libre / 3, 40.0) : libre / 2));
        if (pie) { pant[0] = CGRectMake(x, y, 256 * s, 192 * s); pant[1] = CGRectMake(x, y + 192 * s, 256 * s, 192 * s); }
        else { pant[disposicion == 2 ? 0 : 1] = CGRectMake(x, y, 512 * s, 384 * s); pant[disposicion == 2 ? 1 : 0] = CGRectMake(x + 512 * s, y, 256 * s, 192 * s); }
        if (ver) [self banda:y + 384 * s :l :r :b :t];
    } else {                                                // tumbado, iguales: una sobre otra con los mandos a los lados, o una al lado de otra con ellos debajo
        const bool lado = disposicion == 1;
        const CGFloat sw = lado ? 512 : 256, sh = lado ? 192 : 384, s = [self escala:r - l :b - a - (lado ? zona : 0) :sw :sh];
        const CGFloat x = red(l + (r - l - sw * s) / 2), y = red(a + (b - a - (lado ? zona : 0) - sh * s) / (lado && ver ? 3 : 2));
        pant[0] = CGRectMake(x, y, 256 * s, 192 * s);
        pant[1] = CGRectMake(x + (lado ? 256 * s : 0), y + (lado ? 0 : 192 * s), 256 * s, 192 * s);
        if (ver && lado) [self banda:y + 192 * s :l :r :b :t];
        else if (ver) {
            const CGFloat c = b - m - 110 * t;
            [self cruceta:l + m + 74 * t :c :t]; [self rombo:r - m - 78 * t :c :t];
            sitio[L] = centro(l + m + 44 * t, a + m + 20 * t, 88 * t, 40 * t); sitio[R] = centro(r - m - 44 * t, a + m + 20 * t, 88 * t, 40 * t);
            sitio[MENU] = centro(l + m + 23 * t, a + m + 68 * t, 46 * t, 40 * t); sitio[RAPIDO] = centro(l + m + 76 * t, a + m + 68 * t, 46 * t, 40 * t);
            sitio[SELECT] = centro(r - m - 124 * t, a + m + 66 * t, 70 * t, 30 * t); sitio[START] = centro(r - m - 42 * t, a + m + 66 * t, 70 * t, 30 * t);
        }
    }
    if (!ver) sitio[MENU] = centro(l + m + 23, a + m + 20, 46, 40);
    float v[8];
    for (int i = 0; i < 2; ++i) { v[4 * i] = pant[i].origin.x * k; v[4 * i + 1] = pant[i].origin.y * k; v[4 * i + 2] = pant[i].size.width * k; v[4 * i + 3] = pant[i].size.height * k; }
    tactil_pon_vista(v, (int)std::lround(W * k), (int)std::lround(H * k));
    [self setNeedsDisplay];
}
- (CGPoint)donde:(NSString*)que {                           // (para las pruebas)
    for (int i = 0; i < NSITIO; ++i) if (!CGRectIsNull(sitio[i]) && [que isEqualToString:i == MENU ? @"MENU" : i == RAPIDO ? @"RAPIDO" : kNombre[i]]) return CGPointMake(CGRectGetMidX(sitio[i]), CGRectGetMidY(sitio[i]));
    const CGFloat d = cruz.size.width * 0.33;
    const CGPoint c = CGPointMake(CGRectGetMidX(cruz), CGRectGetMidY(cruz));
    return [que isEqualToString:@"UP"] ? CGPointMake(c.x, c.y - d) : [que isEqualToString:@"DOWN"] ? CGPointMake(c.x, c.y + d) : [que isEqualToString:@"LEFT"] ? CGPointMake(c.x - d, c.y) : CGPointMake(c.x + d, c.y);
}

// los dedos
- (int)que:(CGPoint)p {
    if (!CGRectIsNull(cruz) && std::hypot(p.x - CGRectGetMidX(cruz), p.y - CGRectGetMidY(cruz)) < cruz.size.width * 0.62) return CRUZ;
    int mejor = NADA;
    double d = 1e9;
    for (int i = 0; i < NSITIO; ++i) {
        if (CGRectIsNull(sitio[i])) continue;
        const CGFloat g = en_rombo(i) ? 14 : 7;             // algo más grandes de lo que se ven
        if (!CGRectContainsPoint(CGRectInset(sitio[i], -g, -g), p)) continue;
        const double e = std::hypot(p.x - CGRectGetMidX(sitio[i]), p.y - CGRectGetMidY(sitio[i]));
        if (e < d) { d = e; mejor = i; }
    }
    return mejor != NADA ? mejor : CGRectContainsPoint(pant[1], p) ? LAPIZ : MUERTO;
}
- (uint32_t)direccion:(CGPoint)p {
    const double dx = p.x - CGRectGetMidX(cruz), dy = p.y - CGRectGetMidY(cruz);
    if (std::hypot(dx, dy) < cruz.size.width * 0.12) return 0;
    const int oct = (int)std::lround(std::atan2(dy, dx) / (M_PI / 4)) & 7;      // 0 derecha, 2 abajo, 4 izquierda, 6 arriba
    const uint32_t d = 1u << DER, i = 1u << IZQ, u = 1u << ARR, b = 1u << ABA, t[] = {d, d | b, b, b | i, i, i | u, u, u | d};
    return t[oct];
}
- (void)suelta { [hace removeAllObjects]; teclas = 0; lapiz = NO; tactil_mando(0, false, 0, 0); [self setNeedsDisplay]; }
- (void)cuenta {
    uint32_t t = 0;
    BOOL p = NO;
    for (UITouch* u in hace.keyEnumerator.allObjects) {
        const CGPoint c = [u locationInView:self];
        int h = [hace objectForKey:u].intValue;
        if (en_rombo(h)) { const int n = [self que:c]; if (en_rombo(n) && n != h) { h = n; [hace setObject:@(n) forKey:u]; } }     // deslizando se pasa de uno a otro
        if (h == CRUZ) t |= [self direccion:c];
        else if (h == LAPIZ) { p = YES; px = (int)std::floor((c.x - pant[1].origin.x) / pant[1].size.width * 256); py = (int)std::floor((c.y - pant[1].origin.y) / pant[1].size.height * 192); }
        else if (h >= 0 && h <= RAPIDO) t |= 1u << h;
    }
    const bool cambia = t != teclas;
    teclas = t; lapiz = p;
    tactil_mando(t, p, px, py);
    if (cambia) [self setNeedsDisplay];
}
- (void)touchesBegan:(NSSet<UITouch*>*)s withEvent:(UIEvent*)e {
    for (UITouch* u in s) {
        int q = [self que:[u locationInView:self]];
        if (q == LAPIZ) for (UITouch* o in hace.keyEnumerator) if ([hace objectForKey:o].intValue == LAPIZ) q = MUERTO;             // (solo hay un lápiz)
        if (q == MENU) { [self suelta]; ver_panel(@"menu"); return; }
        [hace setObject:@(q) forKey:u];
    }
    [self cuenta];
}
- (void)touchesMoved:(NSSet<UITouch*>*)s withEvent:(UIEvent*)e { [self cuenta]; }
- (void)touchesEnded:(NSSet<UITouch*>*)s withEvent:(UIEvent*)e { for (UITouch* u in s) [hace removeObjectForKey:u]; [self cuenta]; }
- (void)touchesCancelled:(NSSet<UITouch*>*)s withEvent:(UIEvent*)e { [self touchesEnded:s withEvent:e]; }

// el dibujo
- (void)drawRect:(CGRect)todo {
    const CGFloat alfa = aj_n(@"opacidad", 45) / 100.0;
    auto pinta = [&](UIBezierPath* p, bool on) {
        [rgb(on ? AMBAR : 0x232B42, MIN(1.0, on ? alfa * 2 : alfa * 1.25)) setFill]; [p fill];
        [rgb(TEXTO, alfa) setStroke]; p.lineWidth = 1.5; [p stroke];
    };
    UIColor* claro = rgb(TEXTO, MIN(1.0, alfa * 2 + 0.16));
    if (!CGRectIsNull(cruz)) {
        const CGFloat x = CGRectGetMidX(cruz), y = CGRectGetMidY(cruz), r = cruz.size.width / 2, g = r * 0.34, q = 8;
        UIBezierPath* p = [UIBezierPath bezierPath];        // el contorno de la cruz, con las puntas redondeadas
        const CGPoint v[] = {{x - g, y - r}, {x + g, y - r}, {x + g, y - g}, {x + r, y - g}, {x + r, y + g}, {x + g, y + g}, {x + g, y + r}, {x - g, y + r}, {x - g, y + g}, {x - r, y + g}, {x - r, y - g}, {x - g, y - g}};
        CGMutablePathRef c = CGPathCreateMutable();
        CGPathMoveToPoint(c, nullptr, x, y - r);
        for (int i = 1; i <= 12; ++i) CGPathAddArcToPoint(c, nullptr, v[i % 12].x, v[i % 12].y, v[(i + 1) % 12].x, v[(i + 1) % 12].y, i % 3 == 2 ? 2 : q);
        CGPathCloseSubpath(c);
        p.CGPath = c; CGPathRelease(c);
        pinta(p, false);
        for (int i = 0; i < 4; ++i) {                       // una flecha en cada brazo, encendida al pulsarla
            const int dx = i == 0 ? 1 : i == 1 ? -1 : 0, dy = i == 2 ? -1 : i == 3 ? 1 : 0;
            const CGFloat bx = x + dx * r * 0.66, by = y + dy * r * 0.66, f = r * 0.14;
            UIBezierPath* t = [UIBezierPath bezierPath];
            [t moveToPoint:CGPointMake(bx + dx * f, by + dy * f)]; [t addLineToPoint:CGPointMake(bx - dx * f + dy * f * 1.2, by - dy * f + dx * f * 1.2)]; [t addLineToPoint:CGPointMake(bx - dx * f - dy * f * 1.2, by - dy * f - dx * f * 1.2)]; [t closePath];
            [(teclas >> (DER + i) & 1 ? rgb(AMBAR) : claro) setFill]; [t fill];
        }
    }
    for (int i = 0; i < NSITIO; ++i) {
        const CGRect s = sitio[i];
        if (CGRectIsNull(s)) continue;
        const bool on = i <= RAPIDO && ((teclas >> i & 1) || (i == RAPIDO && rapido));
        const CGFloat u = s.size.height, x = CGRectGetMidX(s), y = CGRectGetMidY(s);
        pinta([UIBezierPath bezierPathWithRoundedRect:s cornerRadius:en_rombo(i) ? s.size.width / 2 : i == L || i == R ? 12 : u / 2], on);
        UIColor* c = on ? rgb(OSCURO) : claro;
        [c setFill];
        if (i == MENU) for (int n = -1; n <= 1; ++n) [[UIBezierPath bezierPathWithRoundedRect:CGRectMake(x - u * 0.2, y + n * u * 0.16 - 1, u * 0.4, 2) cornerRadius:1] fill];
        else if (i == RAPIDO) for (int n = 0; n < 2; ++n) { UIBezierPath* t = [UIBezierPath bezierPath]; const CGFloat o = x - u * 0.2 + n * u * 0.2; [t moveToPoint:CGPointMake(o, y - u * 0.17)]; [t addLineToPoint:CGPointMake(o + u * 0.22, y)]; [t addLineToPoint:CGPointMake(o, y + u * 0.17)]; [t closePath]; [t fill]; }
        else {
            NSDictionary* f = @{NSFontAttributeName: [UIFont systemFontOfSize:en_rombo(i) ? u * 0.42 : i == L || i == R ? u * 0.45 : u * 0.4 weight:UIFontWeightMedium], NSForegroundColorAttributeName: c};
            const CGSize z = [kNombre[i] sizeWithAttributes:f];
            [kNombre[i] drawAtPoint:CGPointMake(x - z.width / 2, y - z.height / 2) withAttributes:f];
        }
    }
}
@end

// ---- las piezas de los menús ----
static UILabel* texto(NSString* s, CGFloat sp, uint32_t color, BOOL negrita) {
    UILabel* t = [UILabel new];
    t.text = s; t.font = [UIFont systemFontOfSize:sp weight:negrita ? UIFontWeightSemibold : UIFontWeightRegular]; t.textColor = rgb(color); t.numberOfLines = 0;
    return t;
}
static UIStackView* pila(UILayoutConstraintAxis eje, CGFloat hueco) { UIStackView* s = [UIStackView new]; s.axis = eje; s.spacing = hueco; return s; }
static UIButton* boton(NSString* s, BOOL fuerte, void (^r)(void)) {
    UIButtonConfiguration* c = UIButtonConfiguration.filledButtonConfiguration;
    c.title = s; c.baseBackgroundColor = rgb(fuerte ? AMBAR : CAJA); c.baseForegroundColor = rgb(fuerte ? OSCURO : TEXTO);
    c.background.cornerRadius = 12; c.cornerStyle = UIButtonConfigurationCornerStyleFixed; c.contentInsets = NSDirectionalEdgeInsetsMake(10, 20, 10, 20);
    UIButton* b = [UIButton buttonWithConfiguration:c primaryAction:[UIAction actionWithHandler:^(UIAction*) { if (r) r(); }]];
    b.pointerInteractionEnabled = YES;
    [b.heightAnchor constraintGreaterThanOrEqualToConstant:48].active = YES;
    return b;
}
static void activa(UIControl* v, BOOL on) { v.enabled = on; v.alpha = on ? 1 : 0.38; }
@interface Fila : UIControl { @public UIStackView* h; void (^hace)(void); void (^largo)(void); }
@end
@implementation Fila
- (instancetype)initWithTitle:(NSString*)t sub:(NSString*)sub {
    self = [super init];
    h = pila(UILayoutConstraintAxisHorizontal, 12);
    h.alignment = UIStackViewAlignmentCenter; h.translatesAutoresizingMaskIntoConstraints = NO; h.userInteractionEnabled = NO;
    UIStackView* c = pila(UILayoutConstraintAxisVertical, 2);
    [c addArrangedSubview:texto(t, 17, TEXTO, NO)];
    if (sub.length) [c addArrangedSubview:texto(sub, 13, GRIS, NO)];
    [c setContentHuggingPriority:1 forAxis:UILayoutConstraintAxisHorizontal];
    [h addArrangedSubview:c];
    [self addSubview:h];
    [NSLayoutConstraint activateConstraints:@[[h.leadingAnchor constraintEqualToAnchor:self.leadingAnchor constant:16], [h.trailingAnchor constraintEqualToAnchor:self.trailingAnchor constant:-16],
        [h.topAnchor constraintEqualToAnchor:self.topAnchor constant:9], [h.bottomAnchor constraintEqualToAnchor:self.bottomAnchor constant:-9], [self.heightAnchor constraintGreaterThanOrEqualToConstant:54]]];
    self.isAccessibilityElement = YES; self.accessibilityLabel = t; self.accessibilityHint = sub; self.accessibilityTraits = UIAccessibilityTraitButton;
    return self;
}
- (void)pon:(UIView*)v { [v setContentHuggingPriority:999 forAxis:UILayoutConstraintAxisHorizontal]; [v setContentCompressionResistancePriority:999 forAxis:UILayoutConstraintAxisHorizontal]; [h addArrangedSubview:v]; }
- (void)al:(void (^)(void))r { hace = r; [self addTarget:self action:@selector(toca) forControlEvents:UIControlEventTouchUpInside]; }
- (void)alMantener:(void (^)(void))r { largo = r; [self addGestureRecognizer:[[UILongPressGestureRecognizer alloc] initWithTarget:self action:@selector(mantiene:)]]; }
- (void)toca { if (hace) hace(); }
- (void)mantiene:(UIGestureRecognizer*)g { if (g.state == UIGestureRecognizerStateBegan && largo) largo(); }
- (void)setHighlighted:(BOOL)on { [super setHighlighted:on]; self.backgroundColor = on ? rgb(0xFFFFFF, 0.08) : nil; }
@end
static UIView* entra(NSString* t, NSString* sub, void (^r)(void)) { Fila* f = [[Fila alloc] initWithTitle:t sub:sub]; [f pon:texto(@"›", 22, GRIS, NO)]; [f al:r]; return f; }
static UIView* interruptor(NSString* t, NSString* sub, BOOL on, void (^r)(BOOL)) {
    Fila* f = [[Fila alloc] initWithTitle:t sub:sub];
    UISwitch* s = [UISwitch new];
    s.on = on; s.onTintColor = rgb(AMBAR);
    [f pon:s];
    __weak Fila* w = f;
    f.accessibilityValue = on ? @"sí" : @"no";
    [f al:^{ [s setOn:!s.on animated:YES]; w.accessibilityValue = s.on ? @"sí" : @"no"; r(s.on); }];
    return f;
}
static UIView* eleccion(NSString* t, NSArray<NSString*>* op, NSInteger v, void (^r)(NSInteger)) {
    v = MAX(0, MIN(v, (NSInteger)op.count - 1));
    Fila* f = [[Fila alloc] initWithTitle:t sub:nil];
    UIButtonConfiguration* c = UIButtonConfiguration.plainButtonConfiguration;
    c.baseForegroundColor = rgb(AMBAR); c.title = op[v]; c.image = [UIImage systemImageNamed:@"chevron.up.chevron.down"]; c.imagePlacement = NSDirectionalRectEdgeTrailing; c.imagePadding = 6;
    c.preferredSymbolConfigurationForImage = [UIImageSymbolConfiguration configurationWithPointSize:11]; c.contentInsets = NSDirectionalEdgeInsetsMake(6, 0, 6, 0);
    UIButton* b = [UIButton buttonWithConfiguration:c primaryAction:nil];
    NSMutableArray* l = [NSMutableArray array];
    [op enumerateObjectsUsingBlock:^(NSString* s, NSUInteger i, BOOL*) {
        UIAction* a = [UIAction actionWithTitle:s image:nil identifier:nil handler:^(UIAction*) { r((NSInteger)i); }];
        a.state = (NSInteger)i == v ? UIMenuElementStateOn : UIMenuElementStateOff;
        [l addObject:a];
    }];
    b.menu = [UIMenu menuWithTitle:@"" children:l]; b.showsMenuAsPrimaryAction = YES; b.accessibilityLabel = [NSString stringWithFormat:@"%@: %@", t, op[v]];
    f->h.userInteractionEnabled = YES; f.isAccessibilityElement = NO;
    [f pon:b];
    return f;
}
static UIView* deslizador(NSString* t, NSInteger v, NSInteger min, NSInteger max, void (^r)(NSInteger)) {
    UIStackView *c = pila(UILayoutConstraintAxisVertical, 4), *f = pila(UILayoutConstraintAxisHorizontal, 8);
    c.layoutMarginsRelativeArrangement = YES; c.directionalLayoutMargins = NSDirectionalEdgeInsetsMake(12, 16, 10, 16);
    UILabel* n = texto([NSString stringWithFormat:@"%ld %%", (long)v], 15, GRIS, NO);
    [n setContentHuggingPriority:999 forAxis:UILayoutConstraintAxisHorizontal];
    [f addArrangedSubview:texto(t, 17, TEXTO, NO)]; [f addArrangedSubview:n];
    UISlider* s = [UISlider new];
    s.minimumValue = min; s.maximumValue = max; s.value = v; s.minimumTrackTintColor = rgb(AMBAR); s.accessibilityLabel = t;
    __weak UISlider* w = s;
    [s addAction:[UIAction actionWithHandler:^(UIAction*) { const NSInteger q = std::lround(w.value / 5) * 5; NSString* x = [NSString stringWithFormat:@"%ld %%", (long)q]; if (![x isEqualToString:n.text]) { n.text = x; r(q); } }] forControlEvents:UIControlEventValueChanged];
    [c addArrangedSubview:f]; [c addArrangedSubview:s];
    return c;
}

// ---- el intercambio: pinta lo que decide movil/intercambio.cpp ----
@interface Ficha : UIView { @public UIImageView* foto; UILabel *nombre, *que; NSString* icono; }
@end
@implementation Ficha
- (instancetype)initWithTitle:(NSString*)t {
    self = [super init];
    self.backgroundColor = rgb(CAJA); self.layer.cornerRadius = 14;
    UIStackView* c = pila(UILayoutConstraintAxisVertical, 4);
    c.alignment = UIStackViewAlignmentLeading; c.translatesAutoresizingMaskIntoConstraints = NO;
    foto = [UIImageView new]; foto.layer.magnificationFilter = kCAFilterNearest;
    nombre = texto(@"", 17, TEXTO, YES); que = texto(@"", 14, GRIS, NO); icono = @"";
    for (UIView* v in @[texto(t, 12, AZUL, YES), foto, nombre, que]) [c addArrangedSubview:v];
    [self addSubview:c];
    [NSLayoutConstraint activateConstraints:@[[foto.widthAnchor constraintEqualToConstant:64], [foto.heightAnchor constraintEqualToConstant:64],
        [c.leadingAnchor constraintEqualToAnchor:self.leadingAnchor constant:14], [c.trailingAnchor constraintEqualToAnchor:self.trailingAnchor constant:-14], [c.topAnchor constraintEqualToAnchor:self.topAnchor constant:12], [c.bottomAnchor constraintLessThanOrEqualToAnchor:self.bottomAnchor constant:-12]]];
    return self;
}
static UIImage* foto64(NSString* b) { return b.length ? icono_rgba([[NSData alloc] initWithBase64EncodedString:b options:0]) : nil; }
- (void)pinta:(NSDictionary*)o {
    NSString* i = tx(o, @"icono");
    if (![i isEqualToString:icono]) { icono = i; foto.image = foto64(i); }
    nombre.text = tx(o, @"nombre"); que.text = tx(o, @"texto");
}
@end
@interface Hueco : UIControl { @public NSInteger i; }
@end
@implementation Hueco
@end
@interface Cambio : UIStackView <UITextFieldDelegate> {
    UIStackView *entrada, *sala, *cajaVer, *rejilla;
    UILabel *nota, *codigo, *estado;
    UIButton *crear, *unir, *copiar, *enviar, *ofrecer, *aceptar, *olvidar, *cajaNombre;
    UITextField* campo;
    Ficha *doy, *recibo;
    NSMutableArray<Hueco*>* huecos;
    NSInteger sel, caja, ncajas;
}
- (void)caja:(NSDictionary*)o;
- (void)pinta:(NSDictionary*)o;
@end
@implementation Cambio
- (instancetype)initWithFrame:(CGRect)fr {
    self = [super initWithFrame:fr];
    self.axis = UILayoutConstraintAxisVertical; self.spacing = 10; sel = -1; huecos = [NSMutableArray array];
    entrada = pila(UILayoutConstraintAxisVertical, 10); sala = pila(UILayoutConstraintAxisVertical, 12);
    // sin código todavía
    crear = boton(@"Crear un código", YES, ^{ manda(@"inter_crea"); });
    campo = [UITextField new];
    campo.attributedPlaceholder = [[NSAttributedString alloc] initWithString:@"XXXXX-XXXXX" attributes:@{NSForegroundColorAttributeName: rgb(GRIS, 0.5)}];
    campo.textColor = rgb(TEXTO); campo.font = [UIFont monospacedSystemFontOfSize:20 weight:UIFontWeightRegular]; campo.backgroundColor = rgb(CAJA); campo.layer.cornerRadius = 12; campo.accessibilityLabel = @"Código";
    campo.autocapitalizationType = UITextAutocapitalizationTypeAllCharacters; campo.autocorrectionType = UITextAutocorrectionTypeNo; campo.spellCheckingType = UITextSpellCheckingTypeNo; campo.returnKeyType = UIReturnKeyJoin; campo.delegate = self;
    campo.leftView = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 16, 1)]; campo.leftViewMode = UITextFieldViewModeAlways;
    [campo.heightAnchor constraintEqualToConstant:52].active = YES;
    __weak Cambio* w = self;
    unir = boton(@"Unirse", NO, ^{ [w une]; });
    for (UIView* v in @[texto(@"Empieza tú", 20, TEXTO, YES), texto(@"Crea un código y pásaselo a la otra persona.", 16, GRIS, NO), crear, texto(@"O únete a alguien", 20, TEXTO, YES), texto(@"Escribe el código que te haya pasado.", 16, GRIS, NO), campo, unir,
        texto(@"Usa la partida guardada: guarda antes en el juego, porque al terminar la aplicación se cierra y se pierde lo que no hayas guardado. Los Pokémon tienen que estar en las cajas del PC. Todos necesitáis la misma versión del juego. Vale igual entre iPad, móviles y ordenadores.", 14, GRIS, NO)]) [entrada addArrangedSubview:v];
    [entrada setCustomSpacing:28 afterView:crear]; [entrada setCustomSpacing:24 afterView:unir];
    // con código
    UIStackView* f = pila(UILayoutConstraintAxisHorizontal, 8);
    f.alignment = UIStackViewAlignmentCenter;
    codigo = texto(@"", 24, AMBAR, YES); codigo.font = [UIFont monospacedSystemFontOfSize:24 weight:UIFontWeightBold];
    [codigo setContentHuggingPriority:1 forAxis:UILayoutConstraintAxisHorizontal];
    copiar = boton(@"Copiar", NO, ^{ [w copia]; }); enviar = boton(@"Enviar", NO, ^{ [w envia]; });
    for (UIView* v in @[codigo, copiar, enviar]) [f addArrangedSubview:v];
    estado = texto(@"", 16, TEXTO, NO);
    UIStackView* dos = pila(UILayoutConstraintAxisHorizontal, 10);
    dos.distribution = UIStackViewDistributionFillEqually;
    doy = [[Ficha alloc] initWithTitle:@"TÚ DAS"]; recibo = [[Ficha alloc] initWithTitle:@"RECIBES"];
    [dos addArrangedSubview:doy]; [dos addArrangedSubview:recibo];
    [dos.heightAnchor constraintGreaterThanOrEqualToConstant:250].active = YES;
    ofrecer = boton(@"Ofrecer este Pokémon", NO, ^{ manda(@"inter_ofrece"); });
    aceptar = boton(@"Aceptar el intercambio", YES, ^{ manda(@"inter_acepta"); });
    olvidar = boton(@"Olvidar este intercambio…", NO, ^{ manda(@"inter_olvida"); });
    cajaVer = pila(UILayoutConstraintAxisVertical, 10);
    UIStackView* g = pila(UILayoutConstraintAxisHorizontal, 8);
    UIButton *a = boton(@"‹", NO, ^{ [w salta:-1]; }), *b = boton(@"›", NO, ^{ [w salta:1]; });
    a.accessibilityLabel = @"Caja anterior"; b.accessibilityLabel = @"Caja siguiente";
    cajaNombre = boton(@"", NO, nil); cajaNombre.showsMenuAsPrimaryAction = YES;
    [cajaNombre setContentHuggingPriority:1 forAxis:UILayoutConstraintAxisHorizontal];
    for (UIView* v in @[a, cajaNombre, b]) [g addArrangedSubview:v];
    rejilla = pila(UILayoutConstraintAxisVertical, 4);
    [cajaVer addArrangedSubview:g]; [cajaVer addArrangedSubview:rejilla];
    for (UIView* v in @[f, estado, dos, ofrecer, aceptar, olvidar, cajaVer]) [sala addArrangedSubview:v];
    nota = texto(@"", 16, AMBAR, NO);
    for (UIView* v in @[nota, entrada, sala]) [self addArrangedSubview:v];
    sala.hidden = YES; nota.hidden = YES;
    return self;
}
- (void)une { [campo resignFirstResponder]; manda(@"inter_une", campo.text); }
- (BOOL)textFieldShouldReturn:(UITextField*)t { [self une]; return NO; }
- (void)copia { UIPasteboard.generalPasteboard.string = codigo.text; }
- (void)envia {
    UIActivityViewController* c = [[UIActivityViewController alloc] initWithActivityItems:@[codigo.text ?: @""] applicationActivities:nil];
    c.popoverPresentationController.sourceView = enviar; c.popoverPresentationController.sourceRect = enviar.bounds;
    [encima() presentViewController:c animated:YES completion:nil];
}
- (void)salta:(NSInteger)d { if (ncajas) manda(@"inter_caja", (caja + d + ncajas) % ncajas); }
- (void)caja:(NSDictionary*)o {
    NSArray *l = lis(o, @"cajas"), *h = lis(o, @"huecos");
    caja = num(o, @"caja"); ncajas = (NSInteger)l.count;
    UIButtonConfiguration* c = cajaNombre.configuration;
    c.title = caja < ncajas ? l[caja] : @""; cajaNombre.configuration = c;
    NSMutableArray* m = [NSMutableArray array];
    const NSInteger esta = caja;
    [l enumerateObjectsUsingBlock:^(NSString* s, NSUInteger i, BOOL*) { UIAction* a = [UIAction actionWithTitle:s image:nil identifier:nil handler:^(UIAction*) { manda(@"inter_caja", (NSInteger)i); }]; if ((NSInteger)i == esta) a.state = UIMenuElementStateOn; [m addObject:a]; }];
    cajaNombre.menu = [UIMenu menuWithTitle:@"" children:m];
    for (UIView* v in rejilla.arrangedSubviews.copy) [v removeFromSuperview];
    [huecos removeAllObjects];
    const NSUInteger cols = 6;
    UIStackView* fila = nil;
    for (NSUInteger k = 0; k < (h.count + cols - 1) / cols * cols; ++k) {
        if (k % cols == 0) { fila = pila(UILayoutConstraintAxisHorizontal, 4); fila.distribution = UIStackViewDistributionFillEqually; [rejilla addArrangedSubview:fila]; }
        if (k >= h.count) { [fila addArrangedSubview:[UIView new]]; continue; }
        NSDictionary* q = h[k];
        Hueco* z = [Hueco new];
        const NSInteger i = z->i = num(q, @"i");
        z.layer.cornerRadius = 12;
        UIImageView* f = [[UIImageView alloc] initWithImage:foto64(tx(q, @"icono"))];
        f.layer.magnificationFilter = kCAFilterNearest; f.contentMode = UIViewContentModeScaleAspectFit;
        UILabel* t = texto(num(q, @"nivel") > 0 ? [NSString stringWithFormat:@"%@ %ld", tx(q, @"nombre"), (long)num(q, @"nivel")] : tx(q, @"nombre"), 12, TEXTO, NO);
        t.numberOfLines = 1; t.lineBreakMode = NSLineBreakByTruncatingMiddle; t.textAlignment = NSTextAlignmentCenter;
        UIStackView* p = pila(UILayoutConstraintAxisVertical, 2);
        p.userInteractionEnabled = NO; p.translatesAutoresizingMaskIntoConstraints = NO;
        [p addArrangedSubview:f]; [p addArrangedSubview:t]; [z addSubview:p];
        [NSLayoutConstraint activateConstraints:@[[f.heightAnchor constraintEqualToConstant:64], [p.leadingAnchor constraintEqualToAnchor:z.leadingAnchor constant:2], [p.trailingAnchor constraintEqualToAnchor:z.trailingAnchor constant:-2], [p.topAnchor constraintEqualToAnchor:z.topAnchor constant:4], [p.bottomAnchor constraintEqualToAnchor:z.bottomAnchor constant:-6]]];
        z.isAccessibilityElement = YES; z.accessibilityLabel = t.text; z.accessibilityTraits = UIAccessibilityTraitButton;
        [z addAction:[UIAction actionWithHandler:^(UIAction*) { manda(@"inter_elige", i); }] forControlEvents:UIControlEventTouchUpInside];
        [fila addArrangedSubview:z]; [huecos addObject:z];
    }
    [self marca];
}
- (void)marca { for (Hueco* z in huecos) { z.backgroundColor = z->i == sel ? rgb(AMBAR, 0.32) : nil; z.selected = z->i == sel; } }
- (void)pinta:(NSDictionary*)o {
    const BOOL s = si(o, @"sala");
    entrada.hidden = s; sala.hidden = !s;
    nota.text = tx(o, @"nota"); nota.hidden = !nota.text.length;
    if (!s) { for (UIControl* c in @[crear, unir, campo]) activa(c, si(o, @"puede")); return; }
    codigo.text = tx(o, @"codigo"); copiar.hidden = enviar.hidden = !si(o, @"copiar");
    estado.text = tx(o, @"estado");
    [doy pinta:obj(o, @"doy")]; [recibo pinta:obj(o, @"recibo")];
    const BOOL e = si(o, @"elige");
    cajaVer.hidden = ofrecer.hidden = !e;
    activa(ofrecer, si(o, @"ofrecer")); activa(aceptar, si(o, @"aceptar"));
    olvidar.hidden = !si(o, @"olvidar");
    sel = num(o, @"sel", -1);
    [self marca];
}
@end

// ---- los menús y todo lo que tapa el juego ----
@interface Paneles : UIView {
    UIScrollView* rollo;
    UIStackView* c;                                         // la columna
    NSLayoutConstraint *medio, *arriba;
    UIProgressView* barra;
@public
    NSString* cual;                                         // el panel abierto
    BOOL tapa;                                              // delante del juego antes de que empiece: no se cierra
    NSDictionary* est;
    Cambio* cambio;
}
@end
@interface Raiz : UIViewController { @public Mandos* mandos; Paneles* paneles; }
@end
static Raiz* raiz();
@implementation Paneles
- (instancetype)initWithFrame:(CGRect)f {
    self = [super initWithFrame:f];
    self.backgroundColor = rgb(FONDO);
    cual = @""; est = @{};
    rollo = [UIScrollView new];
    rollo.translatesAutoresizingMaskIntoConstraints = NO; rollo.keyboardDismissMode = UIScrollViewKeyboardDismissModeInteractive; rollo.alwaysBounceVertical = NO;
    c = pila(UILayoutConstraintAxisVertical, 8);
    c.translatesAutoresizingMaskIntoConstraints = NO;
    [self addSubview:rollo]; [rollo addSubview:c];
    UILayoutGuide *k = rollo.contentLayoutGuide, *v = rollo.frameLayoutGuide;
    NSLayoutConstraint *ancho = [c.widthAnchor constraintEqualToConstant:600];
    arriba = [c.topAnchor constraintEqualToAnchor:k.topAnchor constant:16];
    ancho.priority = 990; arriba.priority = 800;
    medio = [c.centerYAnchor constraintEqualToAnchor:k.centerYAnchor]; medio.priority = 800;
    [NSLayoutConstraint activateConstraints:@[[rollo.topAnchor constraintEqualToAnchor:self.safeAreaLayoutGuide.topAnchor], [rollo.leadingAnchor constraintEqualToAnchor:self.safeAreaLayoutGuide.leadingAnchor], [rollo.trailingAnchor constraintEqualToAnchor:self.safeAreaLayoutGuide.trailingAnchor],
        [rollo.bottomAnchor constraintEqualToAnchor:self.keyboardLayoutGuide.topAnchor], [c.centerXAnchor constraintEqualToAnchor:k.centerXAnchor], [k.widthAnchor constraintEqualToAnchor:v.widthAnchor], ancho, [c.widthAnchor constraintLessThanOrEqualToAnchor:v.widthAnchor constant:-40],
        arriba, [c.topAnchor constraintGreaterThanOrEqualToAnchor:k.topAnchor constant:16], [c.bottomAnchor constraintLessThanOrEqualToAnchor:k.bottomAnchor constant:-24], [k.heightAnchor constraintGreaterThanOrEqualToAnchor:v.heightAnchor]]];
    return self;
}
- (void)mas:(UIView*)v arriba:(CGFloat)a { if (c.arrangedSubviews.count) [c setCustomSpacing:a afterView:c.arrangedSubviews.lastObject]; [c addArrangedSubview:v]; }
- (void)grupo:(NSString*)t :(NSArray<UIView*>*)l {
    if (t) { UIStackView* m = pila(UILayoutConstraintAxisVertical, 0); m.layoutMarginsRelativeArrangement = YES; m.directionalLayoutMargins = NSDirectionalEdgeInsetsMake(0, 16, 0, 0); [m addArrangedSubview:texto(t, 13, AZUL, YES)]; [self mas:m arriba:20]; }
    UIStackView* g = pila(UILayoutConstraintAxisVertical, 0);
    g.backgroundColor = rgb(CAJA); g.layer.cornerRadius = 14; g.clipsToBounds = YES;
    for (UIView* v in l) [g addArrangedSubview:v];
    [self mas:g arriba:t ? 8 : 14];
}
- (void)pon:(NSString*)id titulo:(NSString*)titulo tapa:(BOOL)t {
    const CGPoint y = [cual isEqualToString:id] ? rollo.contentOffset : CGPointZero;
    cual = id; tapa = t;
    barra = nil; cambio = nil;
    for (UIView* v in c.arrangedSubviews.copy) [v removeFromSuperview];
    self.hidden = NO;
    if (t) { arriba.active = NO; medio.active = YES; } else { medio.active = NO; arriba.active = YES; }     // (en medio, o arriba del todo)
    if (!t) {
        const BOOL m = [id isEqualToString:@"menu"];
        UIStackView* h = pila(UILayoutConstraintAxisHorizontal, 8);
        h.alignment = UIStackViewAlignmentCenter;
        __weak Paneles* w = self;
        UIButton* b = [UIButton systemButtonWithImage:[UIImage systemImageNamed:m ? @"xmark" : @"chevron.backward"] target:nil action:nil];
        [b addAction:[UIAction actionWithHandler:^(UIAction*) { [w atras]; }] forControlEvents:UIControlEventTouchUpInside];
        b.tintColor = rgb(TEXTO); b.accessibilityLabel = m ? @"Volver al juego" : @"Atrás";
        [b.widthAnchor constraintEqualToConstant:48].active = YES; [b.heightAnchor constraintEqualToConstant:48].active = YES;
        [h addArrangedSubview:b]; [h addArrangedSubview:texto(titulo, 24, TEXTO, YES)];
        [self mas:h arriba:0];
    }
    dispatch_async(dispatch_get_main_queue(), ^{ [self->rollo layoutIfNeeded]; self->rollo.contentOffset = CGPointMake(0, MIN(y.y, MAX(0, self->rollo.contentSize.height - self->rollo.bounds.size.height))); });
}

// antes del juego
- (void)espera { [self pon:@"espera" titulo:nil tapa:YES]; UILabel* t = texto(@"Bisagra", 28, TEXTO, YES); t.textAlignment = NSTextAlignmentCenter; [self mas:t arriba:0]; }
- (void)bienvenida:(NSString*)why elige:(void (^)(void))e {
    const BOOL mal = why.length > 0;
    [self pon:@"bienvenida" titulo:nil tapa:YES];
    [self mas:texto(mal ? @"Ese archivo no sirve" : @"Elige tu Boundless Black 2", 28, TEXTO, YES) arriba:0];
    [self mas:texto(mal ? why : @"Bisagra no incluye el juego. Elige tu archivo .nds de Pokémon Boundless Black 2; puede estar en el iPad, en iCloud Drive o en un disco USB. Se guarda una copia de 540 MB y no hay que volver a elegirlo.", 17, GRIS, NO) arriba:12];
    [self mas:boton(@"Elegir archivo…", YES, e) arriba:28];
}
- (void)copiando:(double)v {
    if (![cual isEqualToString:@"copia"]) {
        [self pon:@"copia" titulo:nil tapa:YES];
        [self mas:texto(@"Guardando el juego…", 28, TEXTO, YES) arriba:0];
        barra = [[UIProgressView alloc] initWithProgressViewStyle:UIProgressViewStyleDefault]; barra.progressTintColor = rgb(AMBAR);
        [self mas:barra arriba:20]; [self mas:texto(@"Se comprueba a la vez que es el bueno.", 17, GRIS, NO) arriba:14];
    }
    barra.progress = (float)v;
}

// con el juego
- (void)fuera { cual = @""; tapa = NO; cambio = nil; for (UIView* v in c.arrangedSubviews.copy) [v removeFromSuperview]; self.hidden = YES; }
- (void)cierra { [self fuera]; manda(@"panel", @"0"); [raiz()->mandos coloca]; }
- (void)haz:(NSString*)q { [self cierra]; manda(q); }
- (void)atras {
    if ([cual isEqualToString:@"cambio"]) { manda(@"inter_cierra"); return; }
    if (tapa) return;
    if ([cual isEqualToString:@"menu"]) [self cierra];
    else if ([cual isEqualToString:@"botones"]) { manda(@"boton", @"-1"); [self abre:@"ajustes"]; }
    else if ([cual isEqualToString:@"licencias"]) [self abre:@"acerca"];
    else [self abre:@"menu"];
}
- (void)estado:(NSDictionary*)o { est = o; if ([@[@"botones", @"actualizar", @"copias"] containsObject:cual]) [self abre:cual]; }
- (void)cambio:(BOOL)on {
    if (!on) { if ([cual isEqualToString:@"cambio"]) { [self fuera]; manda(@"panel", @"0"); } return; }
    [self pon:@"cambio" titulo:@"Intercambiar Pokémon" tapa:NO];
    cambio = [Cambio new];
    [self mas:cambio arriba:12];
}
- (void)cambia:(NSString*)k :(NSInteger)n { NSMutableDictionary* m = est.mutableCopy; m[k] = @(n); est = m; manda(k, n); [self abre:@"ajustes"]; }
- (void)abre:(NSString*)que {
    if (tapa || [cual isEqualToString:@"cambio"]) return;
    if (!cual.length) manda(@"panel", @"1");
    NSDictionary* act = obj(est, @"act");
    __weak Paneles* w = self;
    if ([que isEqualToString:@"menu"]) {
        [self pon:que titulo:@"Bisagra" tapa:NO];
        [self grupo:nil :@[entra(@"Intercambiar Pokémon", @"Con otra persona, por internet", ^{ [w haz:@"intercambio"]; })]];
        [self grupo:nil :@[interruptor(@"Avance rápido", nil, si(est, @"rapido"), ^(BOOL v) { manda(@"rapido", v); }), interruptor(@"Silenciar", nil, si(est, @"mudo"), ^(BOOL v) { manda(@"mudo", v); }),
            entra(@"Capturar pantalla", @"Se guarda en Fotos", ^{ [w haz:@"foto"]; })]];
        [self grupo:@"Partida" :@[entra(@"Importar partida…", @"Un archivo .sav de Bisagra, de otro aparato o de un ordenador", ^{ manda(@"importa"); }), entra(@"Exportar partida…", nil, ^{ manda(@"exporta"); }),
            entra(@"Copias de seguridad", nil, ^{ [w abre:@"copias"]; }), entra(@"Reiniciar el juego", nil, ^{ manda(@"reinicia"); })]];
        [self grupo:nil :@[entra(@"Ajustes", nil, ^{ [w abre:@"ajustes"]; }), entra(@"Actualizaciones", num(act, @"estado") == 4 ? @"Hay una versión nueva" : nil, ^{ [w abre:@"actualizar"]; }), entra(@"Acerca de Bisagra", nil, ^{ [w abre:@"acerca"]; })]];
    } else if ([que isEqualToString:@"ajustes"]) {
        [self pon:que titulo:@"Ajustes" tapa:NO];
        [self grupo:@"Pantalla" :@[eleccion(@"Pantallas en horizontal", @[@"Una sobre otra", @"Una al lado de otra", @"Superior grande", @"Inferior grande"], num(est, @"disposicion"), ^(NSInteger n) { [w cambia:@"disposicion" :n]; }),
            eleccion(@"Resolución 3D", @[@"Según la pantalla", @"Original de la DS", @"2×", @"3×", @"4×"], num(est, @"res3d"), ^(NSInteger n) { [w cambia:@"res3d" :n]; }),
            interruptor(@"Píxeles iguales", @"Amplía solo a múltiplos exactos", si(est, @"entera"), ^(BOOL v) { manda(@"entera", v); })]];
        [self grupo:@"Mandos táctiles" :@[eleccion(@"Mostrar", @[@"Si no hay un mando", @"Siempre", @"Nunca"], aj_n(@"mandos", 0), ^(NSInteger n) { [aj() setInteger:n forKey:@"mandos"]; [w abre:@"ajustes"]; }),
            deslizador(@"Tamaño", aj_n(@"tamano", 100), 70, 130, ^(NSInteger n) { [aj() setInteger:n forKey:@"tamano"]; }), deslizador(@"Opacidad", aj_n(@"opacidad", 45), 10, 100, ^(NSInteger n) { [aj() setInteger:n forKey:@"opacidad"]; })]];
        [self grupo:@"Mando" :@[entra(@"Botones del mando", si(est, @"mando") ? @"Hay un mando conectado" : @"No hay ningún mando conectado", ^{ [w abre:@"botones"]; })]];
        NSArray* vel = @[@2, @3, @4, @8, @0];
        [self grupo:@"Juego" :@[deslizador(@"Volumen", num(est, @"volumen", 100), 0, 100, ^(NSInteger n) { manda(@"volumen", n); }),
            eleccion(@"Avance rápido", @[@"2×", @"3×", @"4×", @"8×", @"Sin límite"], (NSInteger)[vel indexOfObject:@(num(est, @"velocidad", 4))], ^(NSInteger n) { [w cambia:@"velocidad" :[vel[n] integerValue]]; })]];
    } else if ([que isEqualToString:@"botones"]) {
        [self pon:que titulo:@"Botones del mando" tapa:NO];
        const NSInteger e = num(est, @"espera", -1);
        [self mas:texto(e >= 0 ? @"Pulsa el botón del mando que quieras usar." : si(est, @"mando") ? @"Toca una acción y pulsa después el botón. Mantenla pulsada para dejarla sin botón." : @"Conecta un mando por Bluetooth o USB.", 15, GRIS, NO) arriba:8];
        NSMutableArray* v = [NSMutableArray array];
        for (NSDictionary* o in lis(est, @"botones")) {
            const NSInteger i = num(o, @"i");
            Fila* f = [[Fila alloc] initWithTitle:tx(o, @"nombre") sub:nil];
            [f pon:texto(e == i ? @"Pulsa…" : tx(o, @"boton"), 15, e == i ? AMBAR : GRIS, NO)];
            [f al:^{ manda(@"boton", i); }]; [f alMantener:^{ manda(@"boton_quita", i); }];
            [v addObject:f];
        }
        [self grupo:nil :v];
        [self mas:boton(@"Restaurar los originales", NO, ^{ manda(@"botones_defecto"); }) arriba:16];
    } else if ([que isEqualToString:@"copias"]) {
        [self pon:que titulo:@"Copias de seguridad" tapa:NO];
        NSArray* l = lis(est, @"copias");
        [self mas:texto(l.count ? @"Toca una para volver a ella. La partida actual queda también guardada aquí." : @"Todavía no hay copias. Se hace una al abrir la app, si la partida ha cambiado.", 15, GRIS, NO) arriba:8];
        NSMutableArray* v = [NSMutableArray array];
        [l enumerateObjectsUsingBlock:^(NSString* s, NSUInteger i, BOOL*) { [v addObject:entra(s, nil, ^{ manda(@"restaura", (NSInteger)i); })]; }];
        if (v.count) [self grupo:nil :v];
    } else if ([que isEqualToString:@"actualizar"]) {
        [self pon:que titulo:@"Actualizaciones" tapa:NO];
        const NSInteger st = num(act, @"estado");
        [self mas:texto([NSString stringWithFormat:@"Tienes la versión %@.", tx(act, @"version")], 17, TEXTO, YES) arriba:8];
        if (tx(act, @"texto").length) [self mas:texto(tx(act, @"texto"), 16, st == 7 ? AMBAR : GRIS, NO) arriba:6];
        if (tx(act, @"notas").length) { UIStackView* n = pila(UILayoutConstraintAxisVertical, 0); n.layoutMarginsRelativeArrangement = YES; n.directionalLayoutMargins = NSDirectionalEdgeInsetsMake(12, 16, 12, 16); n.backgroundColor = rgb(CAJA); n.layer.cornerRadius = 14; [n addArrangedSubview:texto(tx(act, @"notas"), 16, TEXTO, NO)]; [self mas:n arriba:14]; }
        UIButton* b = st == 4 ? boton(@"Ir a la descarga", YES, ^{ manda(@"act_instala"); }) : boton(@"Buscar ahora", YES, ^{ manda(@"act_busca"); });
        activa(b, st != 2);
        [self mas:b arriba:16];
        NSString* en = tx(act, @"enlace");
        [self grupo:nil :@[interruptor(@"Buscar al abrir el juego", nil, num(act, @"auto", 1) != 0, ^(BOOL v) { manda(@"act_auto", v); }), entra(@"Enlace de actualizaciones", en, ^{
            UIAlertController* a = [UIAlertController alertControllerWithTitle:@"Enlace de actualizaciones" message:@"Vacío, vuelve al original." preferredStyle:UIAlertControllerStyleAlert];
            [a addTextFieldWithConfigurationHandler:^(UITextField* t) { t.text = en; t.keyboardType = UIKeyboardTypeURL; t.autocorrectionType = UITextAutocorrectionTypeNo; t.autocapitalizationType = UITextAutocapitalizationTypeNone; }];
            __weak UIAlertController* q = a;
            [a addAction:[UIAlertAction actionWithTitle:@"Guardar" style:UIAlertActionStyleDefault handler:^(UIAlertAction*) { manda(@"act_enlace", q.textFields[0].text); }]];
            [a addAction:[UIAlertAction actionWithTitle:@"Cancelar" style:UIAlertActionStyleCancel handler:nil]];
            [encima() presentViewController:a animated:YES completion:nil];
        })]];
    } else if ([que isEqualToString:@"acerca"]) {
        [self pon:que titulo:@"Acerca de Bisagra" tapa:NO];
        [self mas:texto([NSString stringWithFormat:@"Versión %@", tx(act, @"version")], 17, TEXTO, YES) arriba:8];
        [self mas:texto([NSFileManager.defaultManager fileExistsAtPath:[NSBundle.mainBundle.bundlePath stringByAppendingPathComponent:@"Frameworks/traduccion.dylib"]] ? @"Con el juego traducido a código nativo del iPad." : @"Sin traducir: el iPad interpreta el juego.", 16, GRIS, NO) arriba:4];
        [self mas:texto(@"Programa libre (GPL-3.0). No tiene relación con Nintendo ni con The Pokémon Company, ni su aprobación.\n\nUsa nds-nx y melonDS (GPL-3.0), ndskit (MIT), libslirp (BSD) y SDL (zlib).", 16, GRIS, NO) arriba:10];
        [self mas:boton(@"Ver las licencias", NO, ^{ [w abre:@"licencias"]; }) arriba:20];
    } else if ([que isEqualToString:@"licencias"]) {
        [self pon:que titulo:@"Licencias" tapa:NO];
        NSString* s = [NSString stringWithContentsOfFile:[NSBundle.mainBundle pathForResource:@"licencias" ofType:@"txt"] encoding:NSUTF8StringEncoding error:nil];
        for (NSString* t in [s ?: @"No se pueden leer." componentsSeparatedByString:@"\n\f\n"]) [self mas:texto(t, 12, GRIS, NO) arriba:16];
    }
}
@end

// ---- la ventana ----
@implementation Raiz
- (void)loadView {
    self.view = [UIView new];
    mandos = [Mandos new]; paneles = [Paneles new];
    for (UIView* v in @[mandos, paneles]) { v.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight; [self.view addSubview:v]; }
    mandos.hidden = YES;
    [paneles espera];
}
- (BOOL)prefersStatusBarHidden { return YES; }
- (BOOL)prefersHomeIndicatorAutoHidden { return YES; }
- (UIRectEdge)preferredScreenEdgesDeferringSystemGestures { return paneles.hidden ? UIRectEdgeAll : UIRectEdgeNone; }
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskAll; }
@end
static Raiz* raiz() {
    static UIWindow* w;
    static Raiz* r;
    if (!w) {
        UIWindowScene* e = nil;
        for (UIScene* s in UIApplication.sharedApplication.connectedScenes) if ([s isKindOfClass:UIWindowScene.class]) e = (UIWindowScene*)s;
        r = [Raiz new];
        w = e ? [[UIWindow alloc] initWithWindowScene:e] : [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
        w.windowLevel = UIWindowLevelNormal + 1; w.backgroundColor = nil; w.overrideUserInterfaceStyle = UIUserInterfaceStyleDark; w.rootViewController = r;
        [w makeKeyAndVisible];
#if TARGET_OS_SIMULATOR
        pruebas();
#endif
    }
    return r;
}
UIViewController* encima() { UIViewController* c = raiz(); while (c.presentedViewController && !c.presentedViewController.isBeingDismissed) c = c.presentedViewController; return c; }
void ver_bienvenida(NSString* why, void (^e)(void)) { [raiz()->paneles bienvenida:why elige:e]; }
void ver_copiando(double v) { [raiz()->paneles copiando:v]; }
void ver_espera() { (void)raiz().view; [raiz()->paneles espera]; }
void ver_juego() { (void)raiz().view; [raiz()->paneles fuera]; raiz()->mandos.hidden = NO; [raiz()->mandos coloca]; [raiz() setNeedsUpdateOfScreenEdgesDeferringSystemGestures]; }
void ver_estado(NSDictionary* o) { [raiz()->mandos estado:o]; [raiz()->paneles estado:o]; }
void ver_panel(NSString* q) { [raiz()->paneles abre:q]; }
void ver_cambio(bool on) { [raiz()->paneles cambio:on]; }
void ver_trato(NSDictionary* o) { [raiz()->paneles->cambio pinta:o]; }
void ver_caja(NSDictionary* o) { [raiz()->paneles->cambio caja:o]; }

#if TARGET_OS_SIMULATOR
// BISAGRA_TOCA=archivo: por líneas, «espera N» (segundos), «pulsa BOTON N» (centésimas), «lapiz X Y», «abre PANEL», «orden QUE DATO», «toca TEXTO» (lo que
// tenga ese nombre, también en los avisos), «escribe TEXTO». Solo en el simulador.
static UIView* busca(UIView* v, NSString* t) {
    if (v.hidden || v.alpha < 0.01) return nil;
    for (UIView* h in v.subviews.reverseObjectEnumerator) if (UIView* r = busca(h, t)) return r;
    NSString* n = v.accessibilityLabel;
    if (!n.length && [v isKindOfClass:UIButton.class]) n = ((UIButton*)v).configuration.title;
    return [v isKindOfClass:UIControl.class] && ((UIControl*)v).enabled && [n hasPrefix:t] ? v : nil;
}
static void toca(NSString* t) {
    if ([encima() isKindOfClass:UIAlertController.class]) {
        UIAlertController* a = (UIAlertController*)encima();
        for (UIAlertAction* x in a.actions) if ([x.title hasPrefix:t]) { void (^h)(UIAlertAction*) = [x valueForKey:@"handler"]; [a dismissViewControllerAnimated:NO completion:^{ if (h) h(x); }]; return; }
    }
    UIControl* c = (UIControl*)busca(raiz().view, t);
    if (c) [c sendActionsForControlEvents:UIControlEventTouchUpInside]; else NSLog(@"pruebas: no está «%@»", t);
}
void pruebas() {
    static NSMutableArray<NSString*>* l;
    static bool ya;
    if (ya) return;
    ya = true;
    const char* f = std::getenv("BISAGRA_TOCA");
    if (!f) return;
    l = [[NSString stringWithContentsOfFile:@(f) encoding:NSUTF8StringEncoding error:nil] componentsSeparatedByString:@"\n"].mutableCopy;
    static void (^sigue)(void);
    sigue = ^{
        if (!l.count) return;
        NSArray<NSString*>* p = [l[0] componentsSeparatedByString:@" "];
        NSString* resto = l[0].length > p[0].length ? [l[0] substringFromIndex:p[0].length + 1] : @"";
        [l removeObjectAtIndex:0];
        double s = 0.05;
        if ([p[0] isEqualToString:@"espera"]) s = p[1].doubleValue;
        else if ([p[0] isEqualToString:@"toca"]) { toca(resto); s = 0.8; }
        else if ([p[0] isEqualToString:@"abre"]) ver_panel(resto);
        else if ([p[0] isEqualToString:@"orden"]) manda(p[1], p.count > 2 ? p[2] : @"");
        else if ([p[0] isEqualToString:@"escribe"]) { ((UITextField*)busca(raiz().view, @"Código")).text = resto; }
        else if ([p[0] isEqualToString:@"pulsa"] || [p[0] isEqualToString:@"lapiz"]) {
            uint32_t k = 0;
            NSArray* n = @[@"A", @"B", @"SELECT", @"START", @"RIGHT", @"LEFT", @"UP", @"DOWN", @"R", @"L", @"X", @"Y", @"RAPIDO"];
            const bool pen = [p[0] isEqualToString:@"lapiz"];
            if (!pen) k = 1u << [n indexOfObject:p[1]];
            s = pen ? 0.12 : p.count > 2 ? p[2].doubleValue / 100 : 0.1;
            tactil_mando(k, pen, pen ? p[1].intValue : 0, pen ? p[2].intValue : 0);
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(s * 1e9)), dispatch_get_main_queue(), ^{ tactil_mando(0, false, 0, 0); });
            s += 0.12;
        }
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(s * 1e9)), dispatch_get_main_queue(), sigue);
    };
    sigue();
}
#endif
