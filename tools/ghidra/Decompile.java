// Prints the decompiled C of each function. Output is for local study only
// and must not be copied into the repository.
// args: <address-or-function>...
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.listing.Function;

public class Decompile extends OdlScript {
    @Override
    public void run() throws Exception {
        DecompInterface decompiler = new DecompInterface();
        decompiler.openProgram(currentProgram);
        for (String argument : getScriptArgs()) {
            Function function = resolveFunction(argument);
            if (function == null) {
                out("// no function at " + argument);
                continue;
            }
            DecompileResults results = decompiler.decompileFunction(function, 120, monitor);
            out("// ---- " + function.getName() + " @ " + function.getEntryPoint());
            out(results.decompileCompleted() ? results.getDecompiledFunction().getC() : "// " + results.getErrorMessage());
        }
        decompiler.dispose();
    }
}
