// Ghidra post script: one line per function (address, size, name source, name, referenced source files).
// analyzeHeadless ... -postScript ExportFunctions.java <out.tsv>
import java.io.PrintWriter;
import java.util.TreeSet;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Data;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.symbol.Reference;

public class ExportFunctions extends GhidraScript {
    @Override
    public void run() throws Exception {
        try (PrintWriter out = new PrintWriter(getScriptArgs()[0], "UTF-8")) {
            out.println("address\tsize\tsource\tname\tfiles");
            for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
                TreeSet<String> files = new TreeSet<>();
                for (Instruction i : currentProgram.getListing().getInstructions(f.getBody(), true)) {
                    for (Reference r : i.getReferencesFrom()) {
                        Address to = r.getToAddress();
                        Data d = to.isMemoryAddress() ? getDataAt(to) : null;
                        if (d != null && d.getValue() instanceof String) {
                            String s = (String) d.getValue();
                            if (s.matches("(?i).*\\\\(source|dxpcengine)\\\\\\w+\\.(cpp|c|h)")) {
                                files.add(s.substring(s.lastIndexOf('\\') + 1));
                            }
                        }
                    }
                }
                out.println(f.getEntryPoint() + "\t" + f.getBody().getNumAddresses() + "\t"
                        + f.getSymbol().getSource() + "\t" + f.getName(true) + "\t" + String.join(",", files));
            }
        }
    }
}
