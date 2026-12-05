// 動作確認用: 「afterFFT Song」コンポ（setup_song.jsx で作る）に、スペクトラムのバーを並べる。
// バーは「Bar 1」「Bar 2」… という名前で、名前の数字の Band を Y スケールに使う。
// AE でバーを複製すると名前の数字が自動で増えるので、同じエクスプレッションのまま本数を増やせる。
(function () {
    var comp = null;
    for (var i = 1; i <= app.project.numItems; i++) {
        if (app.project.item(i).name == "afterFFT Song") comp = app.project.item(i);
    }
    if (!comp) {
        alert("先に setup_song.jsx でコンポを作ってください");
        return;
    }
    app.beginUndoGroup("afterFFT spectrum setup");
    var fx = comp.layer("Bands").property("ADBE Effect Parade").property(1);
    var counts = [0, 8, 16, 32];
    var n = counts[fx.property("Band Count").value - 1];

    var left = 80, right = comp.width - 80, bottom = comp.height - 60, maxH = 300;
    var step = (right - left) / n;
    for (var b = 1; b <= n; b++) {
        var s = comp.layers.addShape();
        s.name = "Bar " + b;
        var g = s.property("ADBE Root Vectors Group").addProperty("ADBE Vector Group");
        var rect = g.property("ADBE Vectors Group").addProperty("ADBE Vector Shape - Rect");
        rect.property("ADBE Vector Rect Size").setValue([step * 0.8, maxH]);
        // レイヤーの原点がバーの下端になるようにずらす（スケールで上に伸びる）
        rect.property("ADBE Vector Rect Position").setValue([0, -maxH / 2]);
        var fill = g.property("ADBE Vectors Group").addProperty("ADBE Vector Graphic - Fill");
        var t = (b - 1) / Math.max(1, n - 1);
        fill.property("ADBE Vector Fill Color").setValue([1 - 0.7 * t, 0.3 + 0.5 * t, 0.25 + 0.75 * t]);
        s.property("Position").setValue([left + step * (b - 0.5), bottom]);
        s.property("Scale").expression =
            'n = parseInt(thisLayer.name.replace(/\\D/g, ""));\n' +
            'v = thisComp.layer("Bands").effect("afterFFT Audio Bands")("Band " + n);\n' +
            '[100, v]';
    }
    app.endUndoGroup();
})();
