//! ВРЕМЕННЫЙ ЗОНД (удаляется после снятия данных): unset-readbacks по живому ядру.
#![allow(dead_code, unused_variables)]

use forma::prelude::*;

fn win(tag: &str) -> FormaWindow {
    FormaWindowConfig { title: tag.into(), width: 480, height: 360, ..Default::default() }
        .create()
        .expect("forma_window_create")
}

fn fonts_dir() -> String {
    std::env::var("FORMA_FONTS_DIR")
        .unwrap_or_else(|_| concat!(env!("CARGO_MANIFEST_DIR"), "/../../fonts").to_string())
}

const PNG: [u8; 135] = [
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44,
    0x52, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x04, 0x08, 0x06, 0x00, 0x00, 0x00, 0xad,
    0x04, 0x4e, 0x43, 0x00, 0x00, 0x00, 0x4e, 0x49, 0x44, 0x41, 0x54, 0x78, 0xda, 0x05, 0xc1,
    0x31, 0x01, 0xc0, 0x20, 0x00, 0x03, 0xc1, 0x28, 0xe9, 0x8c, 0x88, 0x88, 0x60, 0x46, 0x49,
    0x94, 0x30, 0x23, 0x22, 0x22, 0x98, 0xab, 0xa4, 0x0e, 0xbe, 0x77, 0x92, 0xc4, 0xd0, 0xc3,
    0x94, 0x89, 0x16, 0x47, 0xe1, 0x6a, 0x23, 0xf9, 0x61, 0xd8, 0x4c, 0x2f, 0xe2, 0x70, 0xbc,
    0xb9, 0x2e, 0x52, 0xcc, 0xc8, 0x62, 0x26, 0x24, 0x9b, 0x93, 0x72, 0xf3, 0x22, 0x75, 0x31,
    0x1a, 0x66, 0x37, 0x69, 0x39, 0x7d, 0xb9, 0xfd, 0xf8, 0x01, 0xed, 0xdc, 0x34, 0xf9, 0xc4,
    0x15, 0x12, 0xb8, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
];

#[test]
fn probe_unset_readbacks() {
    let w = win("cfgprobe");

    let b = w.box_create(&FormaBoxConfig::default()).expect("box default");
    let g = b.box_get().expect("box_get");
    println!("BOXa: {:?}", (g.direction.clone(), g.width, g.height, g.min_width, g.max_width,
        g.min_height, g.max_height, g.padding, g.spacing, g.background, g.rounding,
        g.scrollable));
    println!("BOXb: {:?}", (g.clip, g.effects.clone(), g.name.clone(), g.justify.clone()));

    let bt = w.button_create(&FormaButtonConfig::default()).expect("button default");
    let g = bt.button_get().expect("button_get");
    println!("BTNa: {:?}", (g.text.clone(), g.width, g.height, g.min_width, g.max_width,
        g.min_height, g.max_height, g.background, g.hover_background, g.active_background,
        g.text_color, g.hover_text_color));
    println!("BTNb: {:?}", (g.active_text_color, g.border, g.padding,
        g.rounding, g.horizontal_alignment.clone(), g.overflow.clone(), g.disabled,
        g.effects.clone(), g.name.clone()));

    let cb = w.checkbox_create(&FormaCheckboxConfig::default(), None::<fn(Widget, bool)>)
        .expect("checkbox default");
    let g = cb.checkbox_get().expect("checkbox_get");
    println!("CKHa: {:?}", (g.checked, g.width, g.height, g.min_width, g.max_width, g.min_height,
        g.max_height, g.background, g.hover_background, g.active_background));
    println!("CKHb: {:?}", (g.checked_background,
        g.mark_color, g.indicator_size, g.mark_inset, g.rounding, g.disabled, g.name.clone()));

    let fl = w.float_create(&FormaFloatConfig::default()).expect("float default");
    let g = fl.float_get().expect("float_get");
    println!("FLTa: {:?}", (g.width, g.height, g.min_width, g.max_width, g.min_height,
        g.max_height, g.padding, g.background, g.rounding, g.scrollable, g.clip,
        g.effects.clone()));
    println!("FLTb: name={:?}", g.name.clone());

    // image: create WITHOUT source — accepted?
    let im0 = w.image_create(&FormaImageConfig::default());
    println!("IMG default create: {}", im0.is_ok());
    if let Ok(im) = &im0 {
        let g = im.image_get().expect("image_get default");
        println!("IMG0a: {:?}", (g.source.is_some(), g.width, g.height, g.min_width, g.max_width,
            g.min_height, g.max_height, g.fit.clone(), g.horizontal_alignment.clone(),
            g.vertical_alignment.clone(), g.region, g.tint));
        println!("IMG0b: name={:?}", g.name.clone());
    }
    let probe = std::env::temp_dir().join("forma_cfgprobe.png");
    std::fs::write(&probe, &PNG).expect("png");
    let img = FormaImage::load(&w, probe.to_str().unwrap()).expect("image load");
    let im = w.image_create(&FormaImageConfig { source: Some(img.clone()), ..Default::default() })
        .expect("image with source");
    let g = im.image_get().expect("image_get source");
    println!("IMG1: source.same_as={}", g.source.as_ref().map(|s| s.same_as(&img)).unwrap_or(false));

    let ip = w.input_create(&FormaInputConfig::default()).expect("input default");
    let g = ip.input_get().expect("input_get");
    println!("INPa: {:?}", (g.text.clone(), g.placeholder.clone(), g.width, g.height, g.min_width,
        g.max_width, g.min_height, g.max_height, g.background, g.hover_background,
        g.focus_background, g.text_color));
    println!("INPb: {:?}", (g.placeholder_color, g.cursor_color,
        g.selection_color, g.selected_text_color, g.border, g.padding, g.cursor_width,
        g.caret.clone(), g.rounding, g.max_length, g.read_only, g.select_all_on_focus));
    println!("INPc: {:?}", (g.multiline, g.filter.clone(), g.name.clone()));
    // max_length zero vs unset conflation
    let ip2 = w.input_create(&FormaInputConfig { max_length: Some(forma_count(0)), ..Default::default() })
        .expect("input max_length=0");
    println!("INP0: max_length={:?} multiline={:?}", ip2.input_get().unwrap().max_length,
        ip2.input_get().unwrap().multiline);

    let lb = w.label_create(&FormaLabelConfig::default()).expect("label default");
    let g = lb.label_get().expect("label_get");
    println!("LBLa: {:?}", (g.text.clone(), g.width, g.height, g.min_width, g.max_width,
        g.min_height, g.max_height, g.background, g.text_color, g.padding, g.rounding));
    println!("LBLb: {:?}", (
        g.horizontal_alignment.clone(), g.vertical_alignment.clone(), g.overflow.clone(),
        g.effects.clone(), g.name.clone()));

    let pr = w.progress_create(&FormaProgressConfig::default()).expect("progress default");
    let g = pr.progress_get().expect("progress_get");
    println!("PRGa: {:?}", (g.min, g.max, g.value, g.width, g.height, g.min_width, g.max_width,
        g.min_height, g.max_height, g.background, g.fill_color, g.track_height));
    println!("PRGb: rounding={:?} name={:?}", g.rounding, g.name.clone());

    let rc = w.recycler_create(&FormaRecyclerConfig::default(), None::<fn(u64) -> f32>,
        None::<fn(u64) -> u32>);
    println!("REC default create: {}", rc.is_ok());
    if let Ok(r) = &rc {
        println!("REC box_get on recycler: {}", r.box_get().is_some());
        println!("REC slider_get on recycler: {}", r.slider_get().is_some());
    }

    let sp = w.separator_create(&FormaSeparatorConfig::default()).expect("sep default");
    let g = sp.separator_get().expect("separator_get");
    println!("SEPa: {:?}", (g.width, g.height, g.min_width, g.max_width, g.min_height,
        g.max_height, g.color, g.thickness, g.dash_length, g.gap_length, g.style.clone()));
    println!("SEPb: orientation={:?} name={:?}", g.orientation.clone(), g.name.clone());

    let sl = w.slider_create(&FormaSliderConfig::default(), None::<fn(Widget, f32)>)
        .expect("slider default");
    let g = sl.slider_get().expect("slider_get");
    println!("SLDa: {:?}", (g.min, g.max, g.value, g.step, g.width, g.height, g.min_width,
        g.max_width, g.min_height, g.max_height, g.background, g.hover_background));
    println!("SLDb: {:?}", (
        g.active_background, g.fill_color, g.fill_hover_color, g.fill_active_color,
        g.thumb_color, g.thumb_hover_color, g.thumb_active_color, g.thumb_border,
        g.track_height, g.rounding, g.thumb_width, g.thumb_height));
    println!("SLDc: {:?}", (g.thumb_rounding, g.disabled, g.name.clone()));

    let sn = w.spinner_create(&FormaSpinnerConfig::default());
    println!("SPN default create: {}", sn.is_ok());
    if let Ok(s) = &sn {
        let g = s.spinner_get().expect("spinner_get default");
        println!("SPN0a: {:?}", (g.values.clone(), g.selected, g.placeholder.clone(), g.width,
            g.height, g.min_width, g.max_width, g.min_height, g.max_height, g.background,
            g.hover_background, g.active_background));
        println!("SPN0b: {:?}", (g.open_background, g.text_color,
            g.placeholder_color, g.border, g.padding, g.rounding, g.horizontal_alignment.clone(),
            g.disabled, g.indicator_color, g.indicator_size, g.indicator_spacing));
        println!("SPN0c: {:?}", (
            g.popup_background, g.popup_border, g.popup_padding, g.popup_offset,
            g.popup_rounding, g.item_background, g.item_hover_background,
            g.item_active_background, g.selected_item_background, g.item_text_color,
            g.item_hover_text_color, g.selected_item_text_color));
        println!("SPN0d: {:?}", (g.item_height, g.item_padding, g.item_spacing,
            g.item_rounding, g.max_visible_items, g.name.clone()));
    }
    let s2 = w.spinner_create(&FormaSpinnerConfig {
        values: Some(vec!["A".into(), "B".into(), "C".into()]),
        selected: FormaSpinnerSelection::Index(1),
        ..Default::default()
    }).expect("spinner with values");
    let g = s2.spinner_get().unwrap();
    println!("SPN2: values={:?} selected={:?}", g.values, g.selected);
    // empty values probe
    let s3 = w.spinner_create(&FormaSpinnerConfig { values: Some(vec![]), ..Default::default() });
    println!("SPN3 empty-values create: {} get={:?}", s3.is_ok(),
        s3.as_ref().ok().and_then(|x| x.spinner_get()).map(|c| c.values.as_ref().map(|v| v.len())));

    let sw = w.switch_create(&FormaSwitchConfig::default(), None::<fn(Widget, bool)>)
        .expect("switch default");
    let g = sw.switch_get().expect("switch_get");
    println!("SWTa: {:?}", (g.checked, g.width, g.height, g.min_width, g.max_width, g.min_height,
        g.max_height, g.background, g.hover_background, g.active_background));
    println!("SWTb: {:?}", (g.checked_background,
        g.thumb_color, g.rounding, g.thumb_padding, g.disabled, g.name.clone()));

    // tooltip style
    let st0 = w.get_tooltip_style().expect("default tooltip style");
    println!("TIP0a: {:?}", (st0.background, st0.text_color, st0.font_size, st0.padding,
        st0.rounding, st0.max_width));
    println!("TIP0b: delay={:?} font={:?}", st0.delay, st0.font.as_ref().map(|f| match f {
        FormaFontRef::Default => "Default", FormaFontRef::Font(_) => "Font"}));
    let fonts = fonts_dir();
    match FormaFont::load(&w, &format!("{fonts}/sharetech.otf"), 16.0) {
        Ok(font) => {
            let style = FormaTooltipStyle {
                background: Some(FormaColor::from([0.25, 0.5, 0.75, 1.0])),
                text_color: Some(FormaColor::from([0.125, 0.25, 0.375, 1.0])),
                font: Some(FormaFontRef::Font(font.clone())),
                font_size: Some(forma_metric(13.5)),
                padding: Some(FormaPadding::trbl(1.5, 2.5, 3.5, 4.5)),
                rounding: Some(forma_rounding(5.5)),
                max_width: Some(forma_metric(201.5)),
                delay: Some(FormaDuration::sec(0.25)),
            };
            println!("TIP set: {}", w.set_tooltip_style(Some(&style)).is_ok());
            let g = w.get_tooltip_style().expect("style after set");
            println!("TIP1: {:?}", (g.background, g.text_color, g.font_size, g.padding,
                g.rounding, g.max_width, g.delay));
            println!("TIP1 font: {}", g.font.as_ref().map(|f| match f {
                FormaFontRef::Default => "Default",
                FormaFontRef::Font(x) => if x.same_as(&font) { "Font-same" } else { "Font-other" },
            }).unwrap_or("None"));
        }
        Err(e) => println!("TIP font load failed: {e:?}"),
    }

    // per-widget name/text roundtrip probes (string storage)
    let b2 = w.box_create(&FormaBoxConfig { name: Some("mx_probe_name".into()), ..Default::default() })
        .expect("box named");
    println!("BOX-NAME: {:?}", b2.box_get().unwrap().name);
    let b3 = w.box_create(&FormaBoxConfig { name: Some(forma_string("")), ..Default::default() });
    println!("BOX-EMPTYNAME: create_ok={} readback={:?}", b3.is_ok(),
        b3.as_ref().ok().and_then(|x| x.box_get()).map(|g| g.name));

    // effects roundtrip
    let b4 = w.box_create(&FormaBoxConfig {
        effects: Some(vec![forma_effect_gauss_backdrop(4.5)]), ..Default::default() })
        .expect("box fx");
    println!("BOX-FX: {:?}", b4.box_get().unwrap().effects);
    let b5 = w.box_create(&FormaBoxConfig { effects: Some(vec![]), ..Default::default() })
        .expect("box fx empty");
    println!("BOX-FX0: {:?}", b5.box_get().unwrap().effects);

    // size percent/auto probes
    let b6 = w.box_create(&FormaBoxConfig {
        width: Some(FormaSize::percent(0.5)), height: Some(FormaSize::auto()),
        ..Default::default() }).expect("box size");
    let g = b6.box_get().unwrap();
    println!("BOX-SIZE: width={:?} height={:?}", g.width, g.height);

    // color zero-alpha probe
    let b7 = w.box_create(&FormaBoxConfig {
        background: Some(FormaColor::transparent()), ..Default::default() })
        .expect("box bg transparent");
    println!("BOX-BG0: {:?}", b7.box_get().unwrap().background);
    // bool false probe
    let b8 = w.box_create(&FormaBoxConfig { clip: Some(forma_bool(false)), ..Default::default() })
        .expect("box clip false");
    println!("BOX-CLIP-FALSE: {:?}", b8.box_get().unwrap().clip);
    // enum sentinel probe
    let b9 = w.box_create(&FormaBoxConfig {
        direction: Some(FormaDirection::Horizontal),
        justify: Some(FormaJustify::SpaceEvenly), ..Default::default() })
        .expect("box enum");
    let g = b9.box_get().unwrap();
    println!("BOX-ENUM: direction={:?} justify={:?}", g.direction, g.justify);
    // padding/spacing/rounding zero probes
    let b10 = w.box_create(&FormaBoxConfig {
        padding: Some(FormaPadding::padding(0.0)), spacing: Some(forma_spacing(0.0)),
        rounding: Some(forma_rounding(0.0)), ..Default::default() }).expect("box zeros");
    let g = b10.box_get().unwrap();
    println!("BOX-ZERO: padding={:?} spacing={:?} rounding={:?}", g.padding, g.spacing, g.rounding);
    // constraints zero probe
    let b11 = w.box_create(&FormaBoxConfig {
        min_width: Some(forma_metric(0.0)), max_height: Some(forma_metric(0.0)),
        ..Default::default() }).expect("box czero");
    let g = b11.box_get().unwrap();
    println!("BOX-CZERO: min_width={:?} max_height={:?}", g.min_width, g.max_height);

    // range-validation probes: slider value outside [0..1] defaults
    let sl2 = w.slider_create(&FormaSliderConfig { value: Some(forma_float(2.5)), ..Default::default() }, None::<fn(Widget, f32)>);
    println!("SLD value2.5 create: {} readback: {:?}", sl2.is_ok(),
        sl2.as_ref().ok().and_then(|x| x.slider_get()).map(|g| g.value));
    let sl3 = w.slider_create(&FormaSliderConfig { min: Some(forma_float(-77.5)), ..Default::default() }, None::<fn(Widget, f32)>);
    println!("SLD min(-77.5) create: {} readback: {:?}", sl3.is_ok(),
        sl3.as_ref().ok().and_then(|x| x.slider_get()).map(|g| (g.min, g.max, g.value)));
    let sl4 = w.slider_create(&FormaSliderConfig { max: Some(forma_float(-1.5)), ..Default::default() }, None::<fn(Widget, f32)>);
    println!("SLD max(-1.5) create: {} readback: {:?}", sl4.is_ok(),
        sl4.as_ref().ok().and_then(|x| x.slider_get()).map(|g| (g.min, g.max)));
    // progress value>1
    let pr2 = w.progress_create(&FormaProgressConfig { value: Some(forma_float(2.5)), ..Default::default() });
    println!("PRG value2.5 create: {} readback: {:?}", pr2.is_ok(),
        pr2.as_ref().ok().and_then(|x| x.progress_get()).map(|g| g.value));
    let pr3 = w.progress_create(&FormaProgressConfig { min: Some(forma_float(-77.5)), max: Some(forma_float(128.5)), ..Default::default() });
    println!("PRG min/max wide create: {} readback: {:?}", pr3.is_ok(),
        pr3.as_ref().ok().and_then(|x| x.progress_get()).map(|g| (g.min, g.max)));
    // size fixed(0)
    let b12 = w.box_create(&FormaBoxConfig { width: Some(FormaSize::fixed(0.0)), ..Default::default() }).expect("box w0");
    println!("BOX-W0: width={:?}", b12.box_get().unwrap().width);
    // region zero
    // Нулевой region ядро считает невалидным (`width <= 0` в
    // forma_image.c:95-100), поэтому отказ при create — контракт, а не дефект:
    // AL-15 заменил тихий NULL на явный отказ с диагностикой.
    let im0 = w.image_create(&FormaImageConfig { region: Some(forma_image_region(0.0, 0.0, 0.0, 0.0)), ..Default::default() });
    println!("IMG-REGION0: create={} err={:?}", im0.is_ok(), im0.as_ref().err().map(|e| e.name()));
    assert!(im0.is_err(), "нулевой region принят ядром — контракт forma_image.c:98 нарушен");
    let im2 = w.image_create(&FormaImageConfig { region: Some(forma_image_region(0.0, 0.0, 0.5, 0.5)), ..Default::default() }).expect("img region");
    println!("IMG-REGION: {:?}", im2.image_get().unwrap().region);
    // tooltip font Default tri-state
    let st2 = FormaTooltipStyle { font: Some(FormaFontRef::Default), ..Default::default() };
    println!("TIP2 set: {}", w2_set(&w, &st2));
    let g = w.get_tooltip_style().unwrap();
    println!("TIP2 font: {:?}", g.font.as_ref().map(|f| match f { FormaFontRef::Default => "Default", FormaFontRef::Font(_) => "Font" }));
    // spinner selected on base values
    let s4 = w.spinner_create(&FormaSpinnerConfig { values: Some(vec!["M1".into(), "M2".into(), "M3".into()]), ..Default::default() }).expect("spn base");
    println!("SPN4 base-selected: {:?}", s4.spinner_get().unwrap().selected);
    // text field sentinel (label)
    let lb2 = w.label_create(&FormaLabelConfig { text: Some("MX label text 1".into()), ..Default::default() }).expect("lbl text");
    println!("LBL-TEXT: {:?}", lb2.label_get().unwrap().text);
}

fn w2_set(w: &FormaWindow, st: &forma::prelude::FormaTooltipStyle) -> bool {
    w.set_tooltip_style(Some(st)).is_ok()
}

