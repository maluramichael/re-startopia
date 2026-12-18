// Ghidra post script: decompiled C of every function, one file per 64 KB of code, to search while reading.
// analyzeHeadless ... -postScript DecompileAll.java <out dir>
import java.io.File;
import java.io.PrintWriter;
import java.util.HashMap;
import java.util.Map;

import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;

public class DecompileAll extends GhidraScript {
    @Override
    public void run() throws Exception {
        File dir = new File(getScriptArgs()[0]);
        dir.mkdirs();
        DecompInterface decompiler = new DecompInterface();
        decompiler.openProgram(currentProgram);
        Map<String, PrintWriter> files = new HashMap<>();
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
            if (monitor.isCancelled()) break;
            DecompileResults r = decompiler.decompileFunction(f, 20, monitor);
            String name = String.format("%04xxxxx.c", f.getEntryPoint().getOffset() >> 16);
            PrintWriter out = files.get(name);
            if (out == null) files.put(name, out = new PrintWriter(new File(dir, name), "UTF-8"));
            out.println("// ---- " + f.getEntryPoint() + " " + f.getName(true));
            out.println(r.decompileCompleted() ? r.getDecompiledFunction().getC() : "// failed: " + r.getErrorMessage());
        }
        for (PrintWriter out : files.values()) out.close();
        decompiler.dispose();
    }
}
