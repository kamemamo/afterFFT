// 動作確認用: テスト音声とヌルでコンポを作り、afterFFT Audio Bands を適用する
(function () {
    var log = [];
    try {
        // このスクリプトと同じフォルダにあるテスト音声を使う
        var wav = new File(File($.fileName).parent.fsName + "/帯域テスト.wav");
        if (!wav.exists) {
            log.push("not found: " + wav.fsName);
            return log.join("\n");
        }
        app.beginUndoGroup("afterFFT test setup");
        var item = app.project.importFile(new ImportOptions(wav));
        var comp = app.project.items.addComp("afterFFT Test", 1280, 720, 1, 8, 30);
        var audio = comp.layers.add(item);
        var nul = comp.layers.addNull(8);
        nul.name = "Bands";
        var fx = nul.property("ADBE Effect Parade").addProperty("AFFT AudioBands");
        if (!fx) {
            log.push("effect not found");
        } else {
            fx.property("Audio Layer").setValue(audio.index);
            fx.property("Show Meter").setValue(1);
            log.push("effect ok: " + fx.name + " / props=" + fx.numProperties);
        }
        comp.openInViewer();
        app.endUndoGroup();
    } catch (e) {
        log.push("error: " + e.toString());
    }
    return log.join("\n");
})();
