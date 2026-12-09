import java.util.Scanner;

public class InputScanner {
    public static void main(String[] args) {
        Scanner sc = new Scanner(System.in);
        int n = sc.nextInt();
        float f = sc.nextFloat();
        boolean ok = sc.nextBoolean();
        System.out.println(n + f);
        System.out.println(ok);
        sc.close();
    }
}
