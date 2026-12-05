// 動作確認用: 実際の曲でコンポを作り、afterFFT Audio Bands と確認用のシェイプを置く
// 実行すると曲のファイルを選ぶダイアログが出る
(function () {
    var file = File.openDialog("解析する曲のファイルを選んでください");
    if (!file) return;
    app.beginUndoGroup("afterFFT song setup");
    var item = app.project.importFile(new ImportOptions(file));
    var dur = item.duration;
    var comp = app.project.items.addComp("afterFFT Song", 1280, 720, 1, dur, 30);
    var audio = comp.layers.add(item);
    var nul = comp.layers.addNull(dur);
    nul.name = "Bands";
    var fx = nul.property("ADBE Effect Parade").addProperty("AFFT AudioBands");
    fx.property("Audio Layer").setValue(audio.index);

    // 確認用: 4 つの円を帯域の値で拡大縮小する
    var names = ["Bass", "Mid", "High", "Custom"];
    var colors = [[1, 0.3, 0.25], [1, 0.85, 0.2], [0.3, 0.8, 1], [1, 1, 1]];
    for (var i = 0; i < 4; i++) {
        var s = comp.layers.addShape();
        s.name = "Circle " + names[i];
        var g = s.property("ADBE Root Vectors Group").addProperty("ADBE Vector Group");
        var e = g.property("ADBE Vectors Group").addProperty("ADBE Vector Shape - Ellipse");
        e.property("ADBE Vector Ellipse Size").setValue([200, 200]);
        var fill = g.property("ADBE Vectors Group").addProperty("ADBE Vector Graphic - Fill");
        fill.property("ADBE Vector Fill Color").setValue(colors[i]);
        s.property("Position").setValue([200 + i * 290, 360]);
        s.property("Scale").expression =
            'v = thisComp.layer("Bands").effect("afterFFT Audio Bands")("' + names[i] + '");\n' +
            '[20 + v, 20 + v]';
    }
    comp.openInViewer();
    app.endUndoGroup();
})();
