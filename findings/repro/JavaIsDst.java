import java.time.*;
public class JavaIsDst {
  public static void main(String[] a) {
    for (String z : new String[]{"Africa/Windhoek","Europe/Dublin"}) {
      ZoneId id = ZoneId.of(z);
      for (String s : new String[]{"1970-06-01T00:00:00Z","1992-06-01T00:00:00Z","2025-01-15T12:00:00Z","2025-07-15T12:00:00Z"}) {
        Instant i = Instant.parse(s);
        System.out.println(z+" "+s+" offset="+id.getRules().getOffset(i)+" std="+id.getRules().getStandardOffset(i)+" isDST="+id.getRules().isDaylightSavings(i));
      }
    }
    System.out.println(System.getProperty("java.version")+" tzdb "+java.time.zone.ZoneRulesProvider.getVersions("UTC"));
  }
}
