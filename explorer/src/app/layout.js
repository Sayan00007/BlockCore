import './globals.css';

export const metadata = {
  title: 'BlockCore Explorer',
  description: 'Real-time blockchain explorer for the BlockCore network.',
};

export default function RootLayout({ children }) {
  return (
    <html lang="en">
      <body>{children}</body>
    </html>
  );
}
