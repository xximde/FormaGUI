//! Пиксельная сверка на живом ядре — тем же способом, что `tests/vqlab` ядра:
//! чтение backbuffer через `glReadPixels` после кадра и свой записыватель BMP
//! (`tests/vqlab/src/capture.c:92-133`). Никаких платформенных скриншотных API
//! (PrintWindow/BitBlt/DWM) — требование кроссплатформенности.
//!
//! Ключ к «чёрному экрану» прошлых прогонов, измеренный здесь же: кадр ядро
//! считает и рисует и на не показанном окне, потому что гейт в
//! `forma_window_frame` стоит по флагу `window->hidden`, а его у корневого окна
//! при create никто не выставляет (`forma_window_create` флаг не пишет, true
//! появляется только из `forma_window_hide`; `hidden = true` при создании
//! ставят только спутники — forma_window.c:482). Нативная скрытость к этому
//! отношения не имеет. Поэтому достаточно `render()` + readback, а `show()` для
//! приёмки пикселей не требуется и окно не лезет на передний план.
//!
//! Стенд линкует `forma_test_shared` — инструментированную копию тех же
//! источников, с которой работает чёрно-ящичная C-батарея и vqlab
//! (`.cargo/config.toml`): окна создаются с `SDL_WINDOW_HIDDEN |
//! SDL_WINDOW_NOT_FOCUSABLE` (platform/sdl3.c:1117-1127), то есть прогон не
//! перехватывает фокус и не мелькает на экране.
//!
//! Отличие от `capture.c`: там чтение идёт в `GL_BGRA` ради порядка байт BMP на
//! закреплённом стенде. Здесь `GL_RGBA` (ядро OpenGL 1.1, есть на всех трёх
//! платформах), а перестановка выполняется в буфере — проверка не зависит от
//! расширения и от того, отдаёт ли драйвер BGRA.
//!
//! VQLab как исполнитель здесь не переиспользуется напрямую: его сцены — C-код с
//! хардкорным dispatch (`scene_forma.c:1223-1255`), внешних модулей он не грузит,
//! а регистрация новой сцены означала бы правку тестовой обвязки основного
//! репозитория.
//! Поэтому переиспользуется метод и приёмка (readback + побайтовая сверка),
//! а не бинарник.

#![allow(dead_code)]

use std::os::raw::c_void;

// Выбор библиотеки GL на уровне линковки — то же, что generator-выражения в
// CMake ядра (`tests/CMakeLists.txt:45-55`), а не разветвление рабочей логики.
pub mod gl {
    use std::os::raw::c_void;

    #[cfg_attr(windows, link(name = "opengl32"))]
    #[cfg_attr(all(unix, not(target_os = "macos")), link(name = "GL"))]
    #[cfg_attr(target_os = "macos", link(name = "OpenGL"))]
    extern "system" {
        pub fn glReadPixels(
            x: i32,
            y: i32,
            width: i32,
            height: i32,
            format: u32,
            kind: u32,
            pixels: *mut c_void,
        );
        pub fn glGetIntegerv(pname: u32, params: *mut i32);
        pub fn glGetString(name: u32) -> *const u8;
    }
}

pub use gl::*;

const GL_RGBA: u32 = 0x1908;
const GL_UNSIGNED_BYTE: u32 = 0x1401;
const GL_VERSION: u32 = 0x1F02;
const GL_RENDERER: u32 = 0x1F01;

/// Кадры до считывания — как в ядре vqlab (`scene_forma.c:1327-1333`: 4 settle-кадра).
pub const SETTLE_FRAMES: usize = 4;

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Rgb {
    pub r: u8,
    pub g: u8,
    pub b: u8,
}

impl Rgb {
    fn nib(c: u8) -> u8 {
        if c.is_ascii_digit() { c - b'0' } else { (c | 0x20) - b'a' + 10 }
    }

    /// `#rrggbb` в тестовых ожиданиях. Проверяется на месте: опечатка в эталоне
    /// должна ловиться паникой, а не молча сравнивать чёрный с чёрным.
    pub fn hex(v: &str) -> Rgb {
        let b = v.as_bytes();
        let b = if b.first() == Some(&b'#') { &b[1..] } else { b };
        assert!(b.len() == 6 && b.iter().all(|c| c.is_ascii_hexdigit()), "эталон цвета не hex: {v}");
        Rgb {
            r: Self::nib(b[0]) * 16 + Self::nib(b[1]),
            g: Self::nib(b[2]) * 16 + Self::nib(b[3]),
            b: Self::nib(b[4]) * 16 + Self::nib(b[5]),
        }
    }
}

/// Снимок client-области: строки сверху вниз, по 3 байта на пиксель.
pub struct Shot {
    pub w: usize,
    pub h: usize,
    pub rgb: Vec<u8>,
}

impl Shot {
    pub fn pixel(&self, x: usize, y: usize) -> Rgb {
        let i = (y * self.w + x) * 3;
        Rgb {
            r: self.rgb[i],
            g: self.rgb[i + 1],
            b: self.rgb[i + 2],
        }
    }

    pub fn len(&self) -> usize {
        self.w * self.h
    }

    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }

    /// Сколько пикселей попали в `c` с допуском по каналу (sRGB-округление драйвера).
    pub fn hits(&self, c: Rgb, tol: i16) -> usize {
        let mut n = 0usize;
        for p in self.rgb.chunks_exact(3) {
            if (p[0] as i16 - c.r as i16).abs() <= tol
                && (p[1] as i16 - c.g as i16).abs() <= tol
                && (p[2] as i16 - c.b as i16).abs() <= tol
            {
                n += 1;
            }
        }
        n
    }

    /// Доля полностью чёрных пикселей — признак нерендеренного буфера.
    pub fn black_fraction(&self) -> f64 {
        let black = self.hits(Rgb { r: 0, g: 0, b: 0 }, 0);
        black as f64 / self.len().max(1) as f64
    }

    /// Запись 24-битного bottom-up BMP (тот же контейнер, что у `capture.c:30-59`,
    /// без alpha-канала). Возвращает путь для ручной сверки.
    pub fn write_bmp(&self, path: &str) -> std::io::Result<String> {
        let row = self.w * 3;
        let pad = (4 - (row % 4)) % 4;
        let data = (row + pad as usize) * self.h;
        let size = 14 + 40 + data;
        let mut out = Vec::with_capacity(size);
        out.extend_from_slice(b"BM");
        out.extend_from_slice(&(size as u32).to_le_bytes());
        out.extend_from_slice(&0u32.to_le_bytes());
        out.extend_from_slice(&54u32.to_le_bytes());
        out.extend_from_slice(&40u32.to_le_bytes());
        out.extend_from_slice(&(self.w as i32).to_le_bytes());
        out.extend_from_slice(&(self.h as i32).to_le_bytes());
        out.extend_from_slice(&1u16.to_le_bytes());
        out.extend_from_slice(&24u16.to_le_bytes());
        out.extend_from_slice(&0u32.to_le_bytes());
        out.extend_from_slice(&(data as u32).to_le_bytes());
        out.extend_from_slice(&[0u8; 16]);
        for y in (0..self.h).rev() {
            for x in 0..self.w {
                let p = self.pixel(x, y);
                out.extend_from_slice(&[p.b, p.g, p.r]);
            }
            out.extend_from_slice(&vec![0u8; pad as usize]);
        }
        std::fs::write(path, &out)?;
        Ok(path.to_string())
    }
}

/// Строка GL для протокола: версия и рендерер (сверяется с env-тегом стенда).
pub fn gl_identity() -> (String, String) {
    unsafe fn s(name: u32) -> String {
        let p = glGetString(name);
        if p.is_null() {
            return String::new();
        }
        std::ffi::CStr::from_ptr(p as *const i8).to_string_lossy().into_owned()
    }
    unsafe { (s(GL_VERSION), s(GL_RENDERER)) }
}

/// Область чтения с запасом: вне drawable драйвер отдаёт нули (проверено на
/// стенде — за краем окна читается чёрный, ошибок GL не возникает).
pub const READ_AREA: i32 = 1024;

/// Прочитать backbuffer текущего контекста и обрезать до непустой области.
///
/// Размер берётся из содержимого, а не из `GL_VIEWPORT`, потому что состояние
/// вьюпорта после кадра ядра обнулено (замер на стенде: `0x0` при корректном
/// изображении), а публичного запроса пиксельного размера или масштаба окна у
/// ядра нет (`forma_window.h` даёт только логический размер из конфига) — это
/// зафиксированный разрыв API.
///
/// Обрезка по bounding box корректна ровно тогда, когда кадр заполняет окно без
/// чёрных полей по краям; для проверяемых сцен это так (фон окна — ненулевой), а
/// для случая «кадр не отрисован вовсе» служит `black_fraction`.
pub fn grab() -> Shot {
    grab_area(READ_AREA, READ_AREA)
}

pub fn grab_area(w: i32, h: i32) -> Shot {
    let (w, h) = (w.max(1) as usize, h.max(1) as usize);
    let mut rgba = vec![0u8; w * h * 4];
    unsafe {
        glReadPixels(
            0,
            0,
            w as i32,
            h as i32,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            rgba.as_mut_ptr() as *mut c_void,
        )
    };
    // GL читает от нижнего левого угла; переводим в top-down и RGBA -> RGB.
    let mut rgb = vec![0u8; w * h * 3];
    for y in 0..h {
        let src = (h - 1 - y) * w;
        for x in 0..w {
            let s = (src + x) * 4;
            let d = (y * w + x) * 3;
            rgb[d] = rgba[s];
            rgb[d + 1] = rgba[s + 1];
            rgb[d + 2] = rgba[s + 2];
        }
    }
    let (x0, y0, x1, y1) = bbox(&rgb, w, h);
    let cw = x1 - x0;
    let ch = y1 - y0;
    let mut out = vec![0u8; cw * ch * 3];
    for y in 0..ch {
        let s = ((y0 + y) * w + x0) * 3;
        out[y * cw * 3..(y + 1) * cw * 3].copy_from_slice(&rgb[s..s + cw * 3]);
    }
    Shot { w: cw, h: ch, rgb: out }
}

/// Границы непустой (отличной от чёрного) области: `(x0, y0, x1, y1)`, пустой
/// кадр даёт нулевой прямоугольник.
fn bbox(rgb: &[u8], w: usize, h: usize) -> (usize, usize, usize, usize) {
    let (mut x0, mut y0, mut x1, mut y1) = (usize::MAX, usize::MAX, 0usize, 0usize);
    for y in 0..h {
        for x in 0..w {
            let i = (y * w + x) * 3;
            if rgb[i] | rgb[i + 1] | rgb[i + 2] != 0 {
                x0 = x0.min(x);
                y0 = y0.min(y);
                x1 = x1.max(x + 1);
                y1 = y1.max(y + 1);
            }
        }
    }
    if x0 == usize::MAX {
        (0, 0, 0, 0)
    } else {
        (x0, y0, x1, y1)
    }
}

/// Число отличающихся пикселей двух снимков (для сверки «скрыто vs показано»).
pub fn diff_pixels(a: &Shot, b: &Shot, tol: i16) -> usize {
    if a.w != b.w || a.h != b.h {
        return usize::MAX;
    }
    let mut n = 0usize;
    for (p, q) in a.rgb.chunks_exact(3).zip(b.rgb.chunks_exact(3)) {
        if (p[0] as i16 - q[0] as i16).abs() > tol
            || (p[1] as i16 - q[1] as i16).abs() > tol
            || (p[2] as i16 - q[2] as i16).abs() > tol
        {
            n += 1;
        }
    }
    n
}
