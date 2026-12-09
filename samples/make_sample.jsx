// afterFFT Audio Bands のサンプルコンポを、開いているプロジェクトに作る。
// ファイル → スクリプト → スクリプトファイルを実行 で、このファイルを選ぶ。
// 同じフォルダの sample-beat.wav を読み込むので、フォルダごと置いておくこと。
//
// できるもの（コンポ「afterFFT Sample」）
//   - 4 つの円: Bass / Mid / High / Custom の値でスケールが変わる。下に値を表示
//   - 16 本のバー: スペクトラムの Band 1〜16 で高さが変わる
//   - 背景のフラッシュ: Bass が大きいときだけ明るくなる
// 作ったあとに、Bands レイヤーのエフェクトの Analyze を押すと動き出す。
(function () {
    var wav = new File(File($.fileName).parent.fsName + "/sample-beat.wav");
    if (!wav.exists) {
        alert("sample-beat.wav が見つかりません: " + wav.fsName);
        return;
    }

    var W = 1920, H = 1080, FPS = 30;
    var FX = 'thisComp.layer("Bands").effect("afterFFT Audio Bands")';
    var FONT = "HiraginoSans-W6";

    app.beginUndoGroup("afterFFT サンプルを作る");
    var item = app.project.importFile(new ImportOptions(wav));
    var dur = item.duration;
    var comp = app.project.items.addComp("afterFFT Sample", W, H, 1, dur, FPS);
    comp.bgColor = [0.055, 0.06, 0.11];

    // レイヤーは後から足したものが上に来るので、下から順に足す
    var audio = comp.layers.add(item);
    audio.name = "Audio";

    // 解析するエフェクトはヌルに置く（画面には何も描かれない）。
    // 式が参照するので、式を書くレイヤーより先に作っておく
    var nul = comp.layers.addNull(dur);
    nul.name = "Bands";
    var fx = nul.property("ADBE Effect Parade").addProperty("AFFT AudioBands");
    if (fx) {
        fx.property("Audio Layer").setValue(audio.index);
    }

    var bg = comp.layers.addSolid([0.055, 0.06, 0.11], "Background", W, H, 1, dur);

    // Bass が大きいときだけ、画面全体をうっすら明るくする
    var flash = comp.layers.addSolid([0.55, 0.25, 0.4], "Flash (Bass)", W, H, 1, dur);
    flash.property("Opacity").expression =
        'v = ' + FX + '("Bass");\n' +
        'linear(v, 75, 100, 0, 35)';

    function textLayer(text, size, color, pos) {
        var t = comp.layers.addText(text);
        var src = t.property("Source Text");
        var doc = src.value;
        doc.font = FONT;
        doc.fontSize = size;
        doc.applyFill = true;
        doc.fillColor = color;
        doc.applyStroke = false;
        doc.justification = ParagraphJustification.CENTER_JUSTIFY;
        src.setValue(doc);
        t.property("Position").setValue(pos);
        return t;
    }

    function shapeLayer(name, color, makePath) {
        var s = comp.layers.addShape();
        s.name = name;
        var g = s.property("ADBE Root Vectors Group").addProperty("ADBE Vector Group");
        makePath(g.property("ADBE Vectors Group"));
        var fill = g.property("ADBE Vectors Group").addProperty("ADBE Vector Graphic - Fill");
        fill.property("ADBE Vector Fill Color").setValue(color);
        return s;
    }

    // スペクトラムのバー（レイヤー名の数字の Band を使う）
    var BARS = 16, left = 200, right = W - 200, bottom = H - 70, maxH = 200;
    var step = (right - left) / BARS;
    for (var b = 1; b <= BARS; b++) {
        var k = (b - 1) / (BARS - 1);
        var bar = shapeLayer("Bar " + b, [1 - 0.7 * k, 0.3 + 0.5 * k, 0.25 + 0.75 * k], function (vg) {
            var r = vg.addProperty("ADBE Vector Shape - Rect");
            r.property("ADBE Vector Rect Size").setValue([step * 0.72, maxH]);
            r.property("ADBE Vector Rect Roundness").setValue(6);
            // レイヤーの原点がバーの下端になるようにずらす（スケールで上に伸びる）
            r.property("ADBE Vector Rect Position").setValue([0, -maxH / 2]);
        });
        bar.property("Position").setValue([left + step * (b - 0.5), bottom]);
        bar.property("Scale").expression =
            'n = parseInt(thisLayer.name.replace(/\\D/g, ""));\n' +
            'v = ' + FX + '("Band " + n);\n' +
            '[100, v]';
    }

    // 4 つの帯域の円と、値の表示
    var bands = [
        { name: "Bass", color: [1, 0.33, 0.3] },
        { name: "Mid", color: [1, 0.82, 0.25] },
        { name: "High", color: [0.3, 0.8, 1] },
        { name: "Custom", color: [0.95, 0.95, 0.95] }
    ];
    var cy = 400, gap = 400, x0 = W / 2 - gap * 1.5;
    for (var i = 0; i < bands.length; i++) {
        var bd = bands[i], cx = x0 + gap * i;
        var c = shapeLayer("Circle " + bd.name, bd.color, function (vg) {
            vg.addProperty("ADBE Vector Shape - Ellipse").property("ADBE Vector Ellipse Size").setValue([240, 240]);
        });
        c.property("Position").setValue([cx, cy]);
        c.property("Scale").expression =
            'v = ' + FX + '("' + bd.name + '");\n' +
            '[40 + v, 40 + v]';

        var label = textLayer(bd.name.toUpperCase(), 40, bd.color, [cx, cy + 250]);
        label.name = "Label " + bd.name;
        label.property("Source Text").expression =
            'v = ' + FX + '("' + bd.name + '");\n' +
            '"' + bd.name.toUpperCase() + '  " + Math.round(v)';
    }

    var title = textLayer("afterFFT Audio Bands", 34, [1, 1, 1], [W / 2, 90]);
    title.name = "Title";
    title.property("Opacity").setValue(55);

    // ヌルは最後に一番上へ動かす
    nul.moveToBeginning();

    // 使い方の案内（ガイドレイヤーなので、書き出しには写らない）
    var guide = textLayer("Bands レイヤーのエフェクトで Analyze を押すと動きます", 30, [1, 1, 0.6], [W / 2, 160]);
    guide.name = "使い方（書き出しには写らない）";
    guide.guideLayer = true;

    for (var j = 1; j <= comp.numLayers; j++) comp.layer(j).selected = false;
    nul.selected = true;
    comp.openInViewer();
    app.endUndoGroup();

    if (!fx) {
        alert("afterFFT Audio Bands が見つかりません。プラグインを入れて AE を再起動してください。");
    }
})();
