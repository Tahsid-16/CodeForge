public class Casts {
    public static void main(String[] args) {
        float f = 2.5;
        int lossy = f;
        boolean flag = (boolean) 1;
        int fromBool = (int) true;
        System.out.println(lossy);
        System.out.println(flag);
        System.out.println(fromBool);
    }
}
