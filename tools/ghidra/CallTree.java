// Lists the functions a function calls, and those they call, each once with its size in bytes.
// args: <function> [depth]
import java.util.HashSet;
import java.util.Set;
import java.util.TreeSet;

import ghidra.program.model.listing.Function;

public class CallTree extends OdlScript {
    private final Set<Function> seen = new HashSet<>();

    @Override
    public void run() throws Exception {
        String[] arguments = getScriptArgs();
        int depth = arguments.length > 1 ? Integer.decode(arguments[1]) : 16;
        list(resolveFunction(arguments[0]), 0, depth);
    }

    private void list(Function function, int level, int depth) throws Exception {
        boolean first = seen.add(function);
        out("  ".repeat(level) + function.getEntryPoint() + " " + function.getName() + " "
                + function.getBody().getNumAddresses() + (first ? "" : " (above)"));
        if (!first || level == depth || function.isExternal()) {
            return;
        }
        if (function.isThunk()) {
            list(function.getThunkedFunction(true), level + 1, depth);
            return;
        }
        Set<Function> callees = new TreeSet<>((a, b) -> a.getEntryPoint().compareTo(b.getEntryPoint()));
        callees.addAll(function.getCalledFunctions(monitor));
        for (Function callee : callees) {
            list(callee, level + 1, depth);
        }
    }
}
